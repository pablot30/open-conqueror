"""The connection to one robot: over a serial port, the robot's own USB cable
or the Wi-Fi dongle (firmware/dongle/), which conq tells apart by its USB IDs;
or over the robot's own Wi-Fi network, with a port such as tcp:192.168.4.1:100
(network.py).

Robot keeps every message it sends and receives, with a timestamp, so
commands and robot tests can check what happened and save it as a JSON Lines
log.
"""

from __future__ import annotations

import json
import os
import random
import threading
import time
from dataclasses import dataclass
from pathlib import Path
from typing import IO, Any, Callable

from . import network, protocol
from .protocol import (CheckReport, Health, IrCode, LineCalibration, LineResult, LineSample, LinkStatus, ModeResult,
                       ModeSample, MoveResult, Sensors, Telemetry)
from .scan import Reading, readings

BOOT_SECONDS = 2.0  # opening the robot's USB port restarts the UNO through the USB chip's DTR line
DONGLE_READY_S = 30.0  # the dongle may still be finding and joining the robot's network
NETWORK_READY_S = 5.0  # already connected: telemetry comes within a second
DONGLE_USB_IDS = {(0x2341, 0x1002)}  # Arduino UNO R4 WiFi
RESEND_PERIOD_S = 0.1  # well inside the firmware's 300 ms link timeout
TURN_TIMEOUT_S = 12.0  # the firmware gives up on a turn after 10 s
STRAIGHT_EXTRA_S = 2.0  # a straight drive's own time, plus this
SCAN_TIMEOUT_S = 25.0  # a scan takes about 12 s, and each half may take 10 s
CHECK_TIMEOUT_S = 20.0  # the self-check takes about 9 s, and up to 12 s with parts that fail
GYRO_READY_S = 5.0  # after a restart the gyro takes about 1 s to calibrate, longer if the robot is moved


class PortError(Exception):
    pass


def usb_ports() -> list[dict[str, Any]]:
    """Serial ports with a USB vendor ID, which excludes Bluetooth and debug ports."""
    from serial.tools import list_ports

    return [{"port": p.device, "description": p.description, "vid": p.vid, "pid": p.pid,
             "dongle": (p.vid, p.pid) in DONGLE_USB_IDS}
            for p in list_ports.comports() if p.vid is not None]


def is_dongle(port: str) -> bool:
    """Whether a port is the dongle. Aliases such as /dev/serial/by-id/... resolve
    to the device the port list names."""
    if network.is_network_port(port):
        return False
    real = os.path.realpath(port)
    return any(p["dongle"] and os.path.realpath(str(p["port"])) == real for p in usb_ports())


def choose_port(requested: str | None) -> str:
    """The port given, else $CONQ_PORT, else the only USB serial port."""
    if requested:
        return requested
    if os.environ.get("CONQ_PORT"):
        return os.environ["CONQ_PORT"]
    ports = usb_ports()
    if len(ports) == 1:
        return str(ports[0]["port"])
    if not ports:
        raise PortError("No USB serial port found. Is the robot connected?")
    raise PortError("Several USB serial ports found; pick one with --port: "
                    + ", ".join(str(p["port"]) for p in ports))


@dataclass
class Message:
    t: float  # seconds since the connection opened
    direction: str  # "rx" from the robot, "tx" to it, "note" for test notes
    body: str

    def to_dict(self) -> dict[str, Any]:
        return {"t": round(self.t, 4), "dir": self.direction, "msg": self.body}


class Robot:
    def __init__(self, port: str, log_path: Path | None = None, dongle: bool | None = None) -> None:
        self.port = port
        self.via_network = network.is_network_port(port)
        self.via_dongle = not self.via_network and (is_dongle(port) if dongle is None else dongle)
        self.link: LinkStatus | None = None  # the dongle's latest report, or the network link's state
        self.protocol_version: int | None = None  # the robot's, once it has said its version
        self.link_drops: list[float] = []  # times the Wi-Fi link lost the robot
        self._start = time.monotonic()
        self._lock = threading.Lock()
        self.messages: list[Message] = []
        self._serial: Any
        if self.via_network:
            try:
                self._serial = network.NetworkLink(port, self._network_changed)
            except OSError as error:
                raise PortError(f"Couldn't open {port}: {error}") from error
            self.link = LinkStatus(protocol.LINK_CONNECTED, 0)
        else:
            import serial  # imported here so the rest of the package works without pyserial

            baud = protocol.DONGLE_BAUD if self.via_dongle else protocol.BAUD
            try:
                self._serial = serial.Serial(port, baud, timeout=0.05)
            except serial.SerialException as error:
                raise PortError(f"Couldn't open {port}: {error}") from error
        self._log: IO[str] | None = log_path.open("w", encoding="utf-8") if log_path else None
        self.on_message: Callable[[Message], None] | None = None
        # Each move gets a new id: the firmware ignores the id of the move that
        # just ended, so a late resend can't start it again. The neutral that
        # comes before each move makes the firmware forget that id, so any
        # starting id works, even when the robot didn't restart (over Wi-Fi).
        self._move_id = random.randint(1, 255)
        self._running = True
        self._reader = threading.Thread(target=self._read_loop, daemon=True)
        self._reader.start()

    # --- Sending and receiving ---

    @property
    def over_wifi(self) -> bool:
        """Through the dongle or the robot's network: the robot doesn't restart
        when the connection opens, and the link can drop."""
        return self.via_dongle or self.via_network

    def now(self) -> float:
        return time.monotonic() - self._start

    def send(self, data: bytes) -> None:
        self._serial.write(data)
        self._record("tx", data.decode("ascii", errors="replace").strip("{}"))

    def note(self, text: str) -> None:
        """Adds a note to the log, such as the start of a test step."""
        self._record("note", text)

    def close(self) -> None:
        try:
            self.send(protocol.STOP)
            time.sleep(0.1)
        finally:
            self._running = False
            self._reader.join(timeout=1)
            self._serial.close()
            if self._log is not None:
                self._log.close()

    def _record(self, direction: str, body: str) -> None:
        message = Message(self.now(), direction, body)
        with self._lock:
            self.messages.append(message)
            if self._log is not None:
                self._log.write(json.dumps(message.to_dict()) + "\n")
                self._log.flush()
        if self.on_message is not None:
            self.on_message(message)
        if direction == "rx" and body.startswith("V,"):
            self.protocol_version = protocol.reported_protocol(protocol.parse_message(body)[1])
        if direction == "rx" and body.startswith("W,"):
            self._track_link(protocol.parse_link_status(protocol.parse_message(body)[1]))

    def _track_link(self, status: LinkStatus | None) -> None:
        if status is None:
            return
        was_connected = self.link is not None and self.link.connected
        self.link = status
        if was_connected and not status.connected:
            self.link_drops.append(self.now())
            self.note(f"Wi-Fi link lost: {status.describe()}")

    def _network_changed(self, connected: bool, reason: str) -> None:
        if not connected:
            self.note(f"Wi-Fi connection lost: {reason}")
            self._track_link(LinkStatus(protocol.LINK_CONNECTING, 0))
        else:
            self.note("Wi-Fi connection open again")
            self._track_link(LinkStatus(protocol.LINK_CONNECTED, 0))

    def _read_loop(self) -> None:
        splitter = protocol.MessageSplitter()
        while self._running:
            try:
                data = self._serial.read(64)
            except Exception:  # the port went away; stop reading
                return
            for body in splitter.feed(data):
                self._record("rx", body)

    # --- Reading what arrived ---

    def received(self, since: float = 0.0, kind: str | None = None) -> list[Message]:
        with self._lock:
            return [m for m in self.messages if m.direction == "rx" and m.t >= since
                    and (kind is None or protocol.parse_message(m.body)[0] == kind)]

    def telemetry(self, since: float = 0.0, until: float | None = None) -> list[tuple[float, Telemetry]]:
        result = []
        for message in self.received(since, "T"):
            if until is not None and message.t > until:
                continue
            parsed = protocol.parse_telemetry(protocol.parse_message(message.body)[1])
            if parsed is not None:
                result.append((message.t, parsed))
        return result

    def health(self, since: float = 0.0) -> list[tuple[float, Health]]:
        result = []
        for message in self.received(since, "H"):
            parsed = protocol.parse_health(protocol.parse_message(message.body)[1])
            if parsed is not None:
                result.append((message.t, parsed))
        return result

    def sensors(self, since: float = 0.0) -> list[tuple[float, Sensors]]:
        result = []
        for message in self.received(since, "G"):
            parsed = protocol.parse_sensors(protocol.parse_message(message.body)[1])
            if parsed is not None:
                result.append((message.t, parsed))
        return result

    def ir_codes(self, since: float = 0.0) -> list[tuple[float, IrCode]]:
        result = []
        for message in self.received(since, "K"):
            parsed = protocol.parse_ir(protocol.parse_message(message.body)[1])
            if parsed is not None:
                result.append((message.t, parsed))
        return result

    def move_results(self, since: float = 0.0) -> list[tuple[float, MoveResult]]:
        result = []
        for message in self.received(since, "R"):
            parsed = protocol.parse_move_result(protocol.parse_message(message.body)[1])
            if parsed is not None:
                result.append((message.t, parsed))
        return result

    def line_samples(self, since: float = 0.0) -> list[tuple[float, LineSample]]:
        parsed = [(m.t, protocol.parse_line_sample(protocol.parse_message(m.body)[1]))
                  for m in self.received(since, "L")]
        return [(t, sample) for t, sample in parsed if sample is not None]

    def line_results(self, since: float = 0.0) -> list[tuple[float, LineResult]]:
        parsed = [(m.t, protocol.parse_line_result(protocol.parse_message(m.body)[1]))
                  for m in self.received(since, "F")]
        return [(t, result) for t, result in parsed if result is not None]

    def mode_samples(self, since: float = 0.0) -> list[tuple[float, ModeSample]]:
        parsed = [(m.t, protocol.parse_mode_sample(protocol.parse_message(m.body)[1]))
                  for m in self.received(since, "A")]
        return [(t, sample) for t, sample in parsed if sample is not None]

    def mode_results(self, since: float = 0.0) -> list[tuple[float, ModeResult]]:
        parsed = [(m.t, protocol.parse_mode_result(protocol.parse_message(m.body)[1]))
                  for m in self.received(since, "Z")]
        return [(t, result) for t, result in parsed if result is not None]

    def check_reports(self, since: float = 0.0) -> list[tuple[float, CheckReport]]:
        parsed = [(m.t, protocol.parse_check_report(protocol.parse_message(m.body)[1]))
                  for m in self.received(since, "Q")]
        return [(t, report) for t, report in parsed if report is not None]

    def latest(self) -> Telemetry | None:
        samples = self.telemetry()
        return samples[-1][1] if samples else None

    def wait_for(self, predicate: Callable[[], Any], timeout: float, poll: float = 0.02) -> Any:
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            value = predicate()
            if value:
                return value
            time.sleep(poll)
        return None

    # --- Commands ---

    def wait_until_ready(self) -> None:
        """Waits until the robot talks, and makes sure it has said its version:
        over USB it does so when it restarts, and over Wi-Fi it has to be asked.
        So every recording holds the protocol it was made with. This
        doesn't wait for the answer."""
        self._wait_for_telemetry()
        if self.protocol_version is None:
            self.send(protocol.VERSION)

    def _wait_for_telemetry(self) -> None:
        """Over USB, waits for the restart that opening the port causes and the
        first telemetry. Over the dongle the robot doesn't restart: waits for
        telemetry, and says why if none comes. Over the robot's network, the
        same, but it is connected already, so the wait is shorter."""
        if not self.over_wifi:
            self.wait_for(lambda: self.telemetry(), BOOT_SECONDS + 1.0)
            return
        if self.via_network:
            if self.wait_for(lambda: self.telemetry(), NETWORK_READY_S):
                return
            raise PortError(f"Connected to {self.port}, but no messages from the robot after "
                            f"{NETWORK_READY_S:.0f} s. Is the Upload-Cam switch on Cam, and the "
                            "robot's main power on?")
        if self.wait_for(lambda: self.telemetry(), DONGLE_READY_S):
            return
        state = self.link.describe() if self.link else "the dongle isn't answering"
        raise PortError(f"No messages from the robot through the Wi-Fi dongle on {self.port} "
                        f"after {DONGLE_READY_S:.0f} s ({state}). Is the robot on, with the "
                        "Upload-Cam switch on Cam?")

    def link_summary(self) -> dict[str, Any]:
        return {"via": "network" if self.via_network else "dongle" if self.via_dongle else "usb",
                "status": self.link.describe() if self.link else None,
                "rssi_dbm": self.link.rssi_dbm if self.link else None,
                "drops": [round(t, 2) for t in self.link_drops],
                "protocol": {"robot": self.protocol_version, "conq": protocol.PROTOCOL_VERSION,
                             "note": protocol.protocol_note(self.protocol_version)}}

    def dongle_version(self, timeout: float = 1.0) -> dict[str, str] | None:
        since = self.now()
        self.send(protocol.DONGLE_VERSION)
        message = self.wait_for(lambda: self.received(since, "WV"), timeout)
        if not message:
            return None
        values = protocol.parse_message(message[-1].body)[1]
        keys = ["version", "commit", "wifi_firmware"]
        return {key: values[i] if i < len(values) else "" for i, key in enumerate(keys)}

    def version(self, timeout: float = 1.0) -> dict[str, str] | None:
        since = self.now()
        self.send(protocol.VERSION)
        message = self.wait_for(lambda: self.received(since, "V"), timeout)
        if not message:
            return None
        values = protocol.parse_message(message[-1].body)[1]
        keys = ["version", "commit", "protocol"]
        return {key: values[i] if i < len(values) else "" for i, key in enumerate(keys)}

    def stream(self, message: bytes, seconds: float) -> None:
        """Sends one message every 100 ms for this long."""
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            self.send(message)
            time.sleep(RESEND_PERIOD_S)

    def wait_for_gyro(self) -> None:
        """Waits until the latest sensor message has a valid gyro. Opening the
        USB port restarts the robot, and its first telemetry comes before the
        gyro has calibrated, so a move sent right away ends with "no gyro"."""
        def valid() -> bool:
            samples = self.sensors()
            return bool(samples) and samples[-1][1].gyro_status == 0

        if not self.wait_for(valid, GYRO_READY_S):
            raise PortError(f"The robot's gyro wasn't ready after {GYRO_READY_S:.0f} s, so no move was sent. "
                            "Keep the robot still while it starts, and check `conq status`.")

    def next_move_id(self) -> int:
        self._move_id = self._move_id % 255 + 1
        return self._move_id

    def move(self, build: Callable[[int], bytes], timeout: float) -> MoveResult | None:
        """Runs one move (F19): a neutral first, since a move needs one after any
        stop, then the move message every 100 ms until its result arrives (S3).
        build(id) makes the message. Without a result in time, sends a stop and
        returns None."""
        move_id = self.next_move_id()
        message = build(move_id)
        since = self.now()

        def finished() -> MoveResult | None:
            return next((r for _, r in self.move_results(since) if r.move_id == move_id), None)

        self.send(protocol.NEUTRAL)
        end = time.monotonic() + timeout
        while time.monotonic() < end:
            self.send(message)
            result = self.wait_for(finished, RESEND_PERIOD_S, poll=0.01)
            if result is not None:
                return result
        self.send(protocol.STOP)
        return finished()

    def turn(self, degrees: int, rate_dps: int) -> MoveResult | None:
        protocol.turn_message(1, degrees, rate_dps)  # checks the limits before anything is sent
        return self.move(lambda i: protocol.turn_message(i, degrees, rate_dps), TURN_TIMEOUT_S)

    def straight(self, percent: int, seconds: float) -> MoveResult | None:
        protocol.straight_message(1, percent, seconds)
        return self.move(lambda i: protocol.straight_message(i, percent, seconds), seconds + STRAIGHT_EXTRA_S)

    def follow_line(self, speed: int, seconds: float, stop: bool = True) -> LineResult | None:
        """Runs line tracking (F6) for this long, resending every 100 ms to keep
        it alive (S3), then stops it, or just goes quiet if stop is False.
        Returns the robot's result if it ended by itself, or None if it ran for the whole time."""
        run_id = self.next_move_id()

        def finished(since: float) -> LineResult | None:
            return next((r for _, r in self.line_results(since) if r.line_id == run_id), None)

        return self._keep_running(protocol.line_message(run_id, speed), finished, seconds, stop)

    def run_mode(self, mode: int, speed: int, seconds: float, stop: bool = True) -> ModeResult | None:
        """The same for a mode that drives by distance (F7, F8)."""
        run_id = self.next_move_id()

        def finished(since: float) -> ModeResult | None:
            return next((r for _, r in self.mode_results(since) if r.run_id == run_id), None)

        return self._keep_running(protocol.mode_message(run_id, mode, speed), finished, seconds, stop)

    def self_check(self) -> tuple[ModeResult | None, CheckReport | None]:
        """Runs the self-check (F20): how it ended, and its report if it finished."""
        since = self.now()
        result = self.run_mode(protocol.MODE_CHECK, protocol.MODE_DEFAULT_SPEED, CHECK_TIMEOUT_S)
        if result is None or result.result != protocol.MODE_CHECKED:
            return result, None
        return result, next((r for _, r in self.check_reports(since) if r.run_id == result.run_id), None)

    def scan(self) -> tuple[ModeResult | None, list[Reading]]:
        """Runs a scan (F21): how it ended, and what it saw until then."""
        since = self.now()
        result = self.run_mode(protocol.MODE_SCAN, protocol.MODE_DEFAULT_SPEED, SCAN_TIMEOUT_S)
        time.sleep(0.3)  # the last messages
        return result, readings([s for _, s in self.mode_samples(since)])

    def _keep_running(self, message: bytes, finished: Callable[[float], Any], seconds: float, stop: bool) -> Any:
        since = self.now()
        try:
            self.send(protocol.NEUTRAL)
            end = time.monotonic() + seconds
            while time.monotonic() < end:
                self.send(message)
                result = self.wait_for(lambda: finished(since), RESEND_PERIOD_S, poll=0.01)
                if result is not None:
                    return result
            return None
        except BaseException:
            stop = True
            raise
        finally:
            if stop:
                self.send(protocol.STOP)

    def calibration(self, timeout: float = 1.0) -> LineCalibration | None:
        since = self.now()
        self.send(protocol.CALIBRATION)
        found = self.wait_for(lambda: self.received(since, "C"), timeout)
        return protocol.parse_calibration(protocol.parse_message(found[-1].body)[1]) if found else None

    def drive_for(self, left: int, right: int, seconds: float, stop: bool = True) -> None:
        """Drives for this long, as a deliberate new command: neutral first, then
        resends, then a stop unless stop is False."""
        message = protocol.drive_message(left, right)
        try:
            self.send(protocol.NEUTRAL)
            self.stream(message, seconds)
        finally:
            if stop:
                self.send(protocol.STOP)
