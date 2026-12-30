"""Rehearses driving through the camera board, and every way of losing it (F18, S1, S3, S11).

Three real programs run together: conq's link to the robot, the camera board's
firmware in Espressif's emulator, and the UNO's firmware on the simulated robot of
firmware/uno/tests. Simulated: the network, the serial line and the robot's body.
A relay between conq and the board plays the network's faults and an attacker.

It needs what camera_update.py needs, and a C++ compiler. It runs on
Linux and macOS, and takes about a minute after the build:

    python tests/emulator/robot_bridge.py
"""

from __future__ import annotations

import contextlib
import os
import shutil
import signal
import socket
import subprocess
import sys
import tempfile
import threading
import time
from pathlib import Path

import camera_update as emulated
from camera_update import ROOT, check

from conq import link, protocol, updates  # noqa: E402

UNO = ROOT / "firmware" / "uno"
FORWARD = protocol.drive_message(50, 50)
NEUTRAL = protocol.drive_message(0, 0)


def build_uno(folder: Path) -> Path:
    program = folder / "simulated_uno"
    units = [p for p in UNO.glob("*/*/src/*.cpp") if not p.name.endswith("_hw.cpp")]
    includes = [f"-I{p}" for p in [UNO / "tests", UNO / "tests" / "hardware", UNO / "src" / "generated",
                                   *UNO.glob("*/*/src")]]
    subprocess.run([os.environ.get("CXX") or shutil.which("g++") or "c++", "-std=c++11", "-O1", *includes,
                    str(ROOT / "tests" / "emulator" / "simulated_uno.cpp"), str(UNO / "tests" / "robot.cpp"),
                    str(UNO / "tests" / "firmware.cpp"), *map(str, units), "-o", str(program)], check=True)
    return program


class SimulatedRobot:
    """The UNO and its motors, joined to the board's serial line."""

    def __init__(self, program: Path) -> None:
        self.process = subprocess.Popen([program], stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                                        stderr=subprocess.PIPE)
        self.motors: list[tuple[float, int, int]] = []  # when they changed, in s, and their PWM
        self.line: socket.socket | None = None
        threading.Thread(target=self._from_uno, daemon=True).start()
        threading.Thread(target=self._watch, daemon=True).start()

    def join(self, port: int) -> None:
        self.line = socket.create_connection(("127.0.0.1", port))
        threading.Thread(target=self._to_uno, args=(self.line,), daemon=True).start()

    def _to_uno(self, line: socket.socket) -> None:
        with contextlib.suppress(OSError):
            while data := line.recv(256):
                self.write(data)

    def _from_uno(self) -> None:
        while data := os.read(self.process.stdout.fileno(), 256):
            with contextlib.suppress(OSError):
                if self.line is not None:
                    self.line.sendall(data)

    def _watch(self) -> None:
        for text in self.process.stderr:
            ms, left, right = text.split()
            self.motors.append((float(ms) / 1000.0, int(left), int(right)))

    def write(self, data: bytes) -> None:
        self.process.stdin.write(data)
        self.process.stdin.flush()

    def moving(self) -> bool:
        return any(self.motors[-1][1:])

    def moved_since(self, t: float) -> bool:
        at_t = [m for m in self.motors if m[0] <= t][-1:]
        return any(any(m[1:]) for m in at_t + [m for m in self.motors if m[0] > t])

    def wait(self, moving: bool, timeout: float = 3.0) -> float | None:
        """When it started or stopped moving, once it has."""
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            if self.moving() == moving:
                return next(m[0] for i, m in reversed(list(enumerate(self.motors)))
                            if any(m[1:]) == moving and (i == 0 or any(self.motors[i - 1][1:]) != moving))
            time.sleep(0.002)
        return None


class Relay:
    """The network between conq and the board."""

    def __init__(self, port: int) -> None:
        self.board_port = port
        self.listener = socket.create_server(("127.0.0.1", 0))
        self.address = f"127.0.0.1:{self.listener.getsockname()[1]}"
        self.hold = False  # keeps what conq sends
        self.hold_back = False  # and what the board sends
        self.change = None  # what an attacker does to conq's bytes
        self.sockets: list[socket.socket] = []
        self.closed_by_board = 0.0
        threading.Thread(target=self._run, daemon=True).start()

    def _run(self) -> None:
        while True:
            client, _ = self.listener.accept()
            try:
                board = socket.create_connection(("127.0.0.1", self.board_port))
            except OSError:
                client.close()
                continue
            for s in (client, board):
                s.setsockopt(socket.IPPROTO_TCP, socket.TCP_NODELAY, 1)
            self.sockets = [client, board]
            threading.Thread(target=self._pump, args=(client, board, True), daemon=True).start()
            threading.Thread(target=self._pump, args=(board, client, False), daemon=True).start()

    def _pump(self, source: socket.socket, to: socket.socket, from_conq: bool) -> None:
        with contextlib.suppress(OSError):
            while data := source.recv(4096):
                while self.hold if from_conq else self.hold_back:
                    time.sleep(0.002)
                if from_conq and self.change:
                    data = self.change(data)
                to.sendall(data)
        if not from_conq:
            self.closed_by_board = time.monotonic()
        for s in (source, to):
            with contextlib.suppress(OSError):
                s.shutdown(socket.SHUT_RDWR)

    def cut(self) -> None:
        for s in self.sockets:
            with contextlib.suppress(OSError):
                s.shutdown(socket.SHUT_RDWR)


class Driver:
    """Keeps sending a message every 100 ms, as conq does, until told otherwise."""

    def __init__(self, robot: link.Robot) -> None:
        self.robot = robot
        self.message: bytes | None = None
        self.running = True
        threading.Thread(target=self._run, daemon=True).start()

    def _run(self) -> None:
        while self.running:
            if self.message:
                self.robot.send(self.message)
            time.sleep(link.RESEND_PERIOD_S)


def rehearse(flash: Path, uno: SimulatedRobot, paired: updates.Paired) -> None:
    with socket.create_server(("127.0.0.1", 0)) as probe:
        serial_port = probe.getsockname()[1]
    extra = ["-serial", f"tcp:127.0.0.1:{serial_port},server=on,wait=off,nodelay=on"]
    board = emulated.Emulator(flash, extra)
    relay = Relay(board.port)
    paired.address = relay.address
    paired.save()
    robot: link.Robot | None = None

    def connect() -> link.Robot:
        end = time.monotonic() + 40
        while True:
            try:
                opened = link.Robot("board")
                break
            except link.PortError:
                if time.monotonic() > end:
                    raise
                time.sleep(0.5)
        opened.wait_until_ready()
        return opened

    def reconnected(since: int) -> None:
        robot.wait_for(lambda: len(robot.link_drops) > since and robot.link.connected, 15)

    def drive() -> None:
        driver.message = None
        time.sleep(0.4)
        robot.send(NEUTRAL)
        driver.message = FORWARD
        if uno.wait(True) is None:
            check("drives before the next step", False)
        time.sleep(0.5)

    def stops(name: str, since: float, within: float) -> None:
        at = uno.wait(False, within + 1)
        check(name, at is not None and at - since <= within,
              f"after {1000 * (at - since):.0f} ms" if at else "it keeps moving")

    def stays_stopped(name: str, seconds: float = 1.5) -> None:
        start = time.monotonic()
        time.sleep(seconds)
        check(name, not uno.moved_since(start))

    try:
        time.sleep(1)
        uno.join(serial_port)
        robot = connect()
        driver = Driver(robot)
        version = robot.version()
        check("conq reaches the UNO through the board", bool(version) and int(version["protocol"]) > 0, version)
        robot.wait_for(lambda: False, 3)
        count = len(robot.telemetry(robot.now() - 2.0))
        check("telemetry arrives 10 times a second", 18 <= count <= 22, f"{count} in 2 s")

        delays = []
        for _ in range(20):
            robot.send(NEUTRAL)
            time.sleep(0.15)
            sent = time.monotonic()
            robot.send(FORWARD)
            started = uno.wait(True)
            delays.append(1000 * (started - sent) if started else 9999)
            robot.send(protocol.STOP)
            uno.wait(False)
        delays.sort()
        check("a command reaches the motors", delays[-1] < 150, f"typically {delays[10]:.0f} ms, at most {delays[-1]:.0f}")

        drive()
        sent = time.monotonic()
        robot.send(protocol.STOP)
        stops("a stop from the computer (S1)", sent, 0.150)
        stays_stopped("and drive messages that keep coming don't restart it")

        drive()
        drops, cut = len(robot.link_drops), time.monotonic()
        relay.cut()
        stops("the connection breaks (S3)", cut, 0.150)
        reconnected(drops)
        stays_stopped("conq connects again and keeps driving, without a neutral: it stays stopped")

        drive()
        drops, cut = len(robot.link_drops), time.monotonic()
        relay.hold = relay.hold_back = True
        stops("the network goes silent (S3)", cut, 0.450)
        time.sleep(1.5)
        relay.hold = relay.hold_back = False
        reconnected(drops)

        driver.message = None
        uno.write(b"\x01")
        time.sleep(3)
        check("the IR remote starts line tracking, with a computer there", uno.moving())
        drops, cut = len(robot.link_drops), time.monotonic()
        relay.hold = relay.hold_back = True
        stops("the network goes silent: the board stops that too", cut, 1.4)
        relay.hold = relay.hold_back = False
        reconnected(drops)

        # Commands held back on the network, then let go all at once.
        drive()
        driver.message = NEUTRAL
        time.sleep(0.3)
        relay.hold = True
        robot.send(NEUTRAL)
        driver.message = FORWARD
        time.sleep(0.8)
        start = time.monotonic()
        driver.message = None
        relay.hold = False
        time.sleep(0.6)
        late = robot.link_summary()["late"]
        check("commands held back for 0.8 s: the old ones are dropped, the neutral too, so it doesn't move",
              late >= 3 and not uno.moved_since(start), f"{late} dropped")

        drive()
        drops, cut = len(robot.link_drops), time.monotonic()
        relay.change = lambda data: data.replace(b"D,50,50", b"D,90,90")
        stops("someone changes a command: the connection ends and it stops (S11)", cut, 0.300)
        check("and the changed command never reached the motors",
              max(abs(m[1]) for m in uno.motors[-3:]) <= max(abs(m[1]) for m in uno.motors[:-3]))
        relay.change = None
        reconnected(drops)

        # Someone without the key.
        start = time.monotonic()
        robot.close()
        driver.running = False
        stranger = socket.create_connection(("127.0.0.1", board.port))
        stranger.sendall(b"{D,0,0}{D,50,50}{R}{D,50,50}")
        time.sleep(1)
        stranger.close()
        check("a stranger can't drive it (S11)", not uno.moved_since(start + 0.5))

        robot = connect()
        driver = Driver(robot)
        drive()
        cut = time.monotonic()
        board.process.send_signal(signal.SIGSTOP)
        stops("the board freezes (S3)", cut, 0.450)
        board.process.send_signal(signal.SIGCONT)
        time.sleep(3)
        drive()
        cut = time.monotonic()
        board.stop()
        stops("the board dies (S3)", cut, 0.450)
        driver.message = None

        uno.write(b"\x01")
        time.sleep(3)
        check("without a board, the IR remote still starts line tracking", uno.moving())
        board = emulated.Emulator(flash, extra)
        time.sleep(0.3)
        uno.join(serial_port)
        stops("the board starts again and stops what it can't know about", time.monotonic(), 15)
    finally:
        if robot is not None:
            with contextlib.suppress(OSError):
                robot.close()
        board.stop()
        uno.process.kill()


def main() -> int:
    if not os.environ.get("IDF_PATH") or not shutil.which("qemu-system-xtensa"):
        sys.exit("This needs ESP-IDF's environment and Espressif's qemu-system-xtensa on PATH.")
    emulated.build()
    emulated.dev.write_build_info("uno", emulated.dev.git_commit())
    with tempfile.TemporaryDirectory() as name:
        folder = Path(name)
        os.environ["CONQ_KEYS"] = str(folder / "keys")
        paired = updates.Paired.new()
        flash = emulated.flash_image(paired, updates.create_key(""), folder)
        rehearse(flash, SimulatedRobot(build_uno(folder)), paired)
    print(f"{emulated.failures} failed" if emulated.failures else "Everything passed.")
    return 1 if emulated.failures else 0


if __name__ == "__main__":
    sys.exit(main())
