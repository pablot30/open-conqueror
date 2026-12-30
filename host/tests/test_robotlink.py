"""The robot through the paired camera board (F18, S3, S11), against a simulated board on this computer."""

import contextlib
import os
import socket
import tempfile
import threading
import time
import unittest
from pathlib import Path
from unittest import mock

from conq import boardlink, link, network, protocol, robotlink, updates

TELEMETRY = b"U,T,1000,0,0,0,7400,0"


def wait_until(predicate, timeout: float = 3.0) -> bool:
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        if predicate():
            return True
        time.sleep(0.01)
    return False


class SimulatedBoard:
    """Pairs, then beats, sends telemetry and checks every message, as firmware/camera/services/bridge."""

    def __init__(self, key: bytes, old_firmware: bool = False) -> None:
        self.key, self.old_firmware = key, old_firmware
        self.listener = socket.create_server(("127.0.0.1", 0))
        self.address = f"127.0.0.1:{self.listener.getsockname()[1]}"
        self.received: list[bytes] = []  # beat and message, as the board reads them
        self.connections = 0
        self.beating = True
        self.late = 0
        self.inject = b""  # sent as it is
        self.wrong: list[bytes] = []
        self.drop = False
        threading.Thread(target=self.run, daemon=True).start()

    def run(self) -> None:
        while True:
            try:
                client, _ = self.listener.accept()
            except OSError:
                return
            with client, contextlib.suppress(OSError, ValueError):
                self.connections += 1
                self.serve(client)

    def line(self, client: socket.socket) -> bytes:
        body = b""
        while not body.endswith(b"}"):
            byte = client.recv(1)
            if not byte:
                raise OSError
            body += byte
        return body[1:-1]

    def serve(self, client: socket.socket) -> None:
        mine = os.urandom(16)
        client.sendall(b"{A," + mine.hex().encode() + b"}\n")
        _, theirs, _ = self.line(client).decode().split(",")
        computers = bytes.fromhex(theirs)
        client.sendall(f"{{A,1,{boardlink.proof(self.key, 'board', mine, computers)}}}\n".encode())
        if self.line(client) != b"R":
            return
        if self.old_firmware:
            client.sendall(b"{E,1}\n")
            return
        client.sendall(b"{R,0}\n")
        to_board = boardlink.session_key(self.key, "to board", mine + computers)
        to_computer = boardlink.session_key(self.key, "to computer", mine + computers)
        client.settimeout(0.02)
        sent = received = beat = 0
        pending, last = b"", 0.0
        self.drop = False
        while not self.drop:
            if self.beating and time.monotonic() - last >= 0.1:
                last = time.monotonic()
                beat += 1
                for text in (f"B,{beat},{self.late}".encode(), TELEMETRY):
                    client.sendall(b"{" + robotlink.tag(to_computer, sent, text) + b"," + text + b"}")
                    sent += 1
            if self.inject:
                client.sendall(self.inject)
                self.inject = b""
            with contextlib.suppress(TimeoutError):
                data = client.recv(256)
                if not data:
                    return
                pending += data
            while b"}" in pending:
                line, _, pending = pending.partition(b"}")
                text = line[18:]
                if line[1:17] != robotlink.tag(to_board, received, text):
                    self.wrong.append(line)
                    return
                received += 1
                self.received.append(text)

    def messages(self) -> list[bytes]:
        return [text.partition(b",")[2] for text in self.received]


class ThroughTheBoard(unittest.TestCase):
    def setUp(self) -> None:
        folder = tempfile.TemporaryDirectory()
        self.addCleanup(folder.cleanup)
        patch = mock.patch.dict(os.environ, {"CONQ_KEYS": str(Path(folder.name) / "keys")})
        patch.start()
        self.addCleanup(patch.stop)

    def pair(self, **options) -> SimulatedBoard:
        paired = updates.Paired.new()
        board = SimulatedBoard(paired.link_key, **options)
        self.addCleanup(board.listener.close)
        paired.address = board.address
        paired.save()
        return board

    def open(self) -> link.Robot:
        robot = link.Robot("board")
        self.addCleanup(robot.close)
        return robot

    def test_messages_go_both_ways(self) -> None:
        board, robot = self.pair(), self.open()
        robot.wait_until_ready()
        robot.send(protocol.drive_message(0, 0))
        robot.send(protocol.drive_message(30, -30))
        self.assertTrue(wait_until(lambda: b"D,30,-30" in board.messages()))
        self.assertEqual(robot.telemetry()[0][1].battery_mv, 7400)
        self.assertEqual({m.body for m in robot.received()}, {"T,1000,0,0,0,7400,0"})  # no beats
        self.assertTrue(wait_until(lambda: board.messages().count(b"") >= 5))  # each beat is answered
        beats = [int(text.partition(b",")[0]) for text in board.received]
        self.assertEqual(beats, sorted(beats))
        self.assertGreater(beats[-1], beats[0])
        board.late = 2
        self.assertTrue(wait_until(lambda: robot.link_summary()["late"] == 2))
        self.assertEqual(robot.link_summary()["via"], "board")
        self.assertEqual(board.wrong, [])

    def test_two_threads_can_send(self) -> None:
        board, robot = self.pair(), self.open()
        threads = [threading.Thread(target=lambda: [robot.send(b"{V}") for _ in range(200)]) for _ in range(3)]
        for thread in threads:
            thread.start()
        for thread in threads:
            thread.join()
        self.assertTrue(wait_until(lambda: board.messages().count(b"V") == 600))
        self.assertEqual((board.wrong, robot.link_drops), ([], []))

    def test_close_sends_a_stop(self) -> None:
        board = self.pair()
        link.Robot("board").close()
        self.assertTrue(wait_until(lambda: b"S" in board.messages()))

    def test_a_false_message_ends_the_connection(self) -> None:
        with mock.patch.object(network, "REOPEN_PERIOD_S", 0.1):
            board, robot = self.pair(), self.open()
            for false in (b"{0123456789abcdef,U,R,1,1,0}", b"{T,1,0,0,0,7400,0}", b"x" * 200):
                drops, opened = len(robot.link_drops), board.connections
                board.inject = false
                self.assertTrue(wait_until(lambda: len(robot.link_drops) > drops))
                self.assertTrue(wait_until(lambda: robot.link.connected and board.connections > opened))
        self.assertEqual(robot.received(kind="R"), [])

    def test_silence_ends_the_connection_and_it_opens_again(self) -> None:
        with mock.patch.object(network, "REOPEN_PERIOD_S", 0.1), \
                mock.patch.object(robotlink, "BOARD_TIMEOUT_S", 0.3):
            board, robot = self.pair(), self.open()
            board.beating = False
            self.assertTrue(wait_until(lambda: robot.link_drops))
            robot.send(protocol.drive_message(30, 30))  # dropped, not kept for later
            board.beating = True
            self.assertTrue(wait_until(lambda: robot.link.connected and board.connections >= 2))
            robot.send(protocol.STOP)
            self.assertTrue(wait_until(lambda: b"S" in board.messages()))
        self.assertNotIn(b"D,30,30", board.messages())

    def test_says_what_to_do(self) -> None:
        with self.assertRaisesRegex(link.PortError, "conq board pair"):
            link.Robot("board")
        self.pair(old_firmware=True)
        with self.assertRaisesRegex(link.PortError, "too old"):
            link.Robot("board")

    def test_the_port_can_name_the_address(self) -> None:
        board = self.pair()
        paired = updates.Paired.load()
        paired.address = "127.0.0.1:1"
        paired.save()
        robot = link.Robot(f"board:{board.address}")
        self.addCleanup(robot.close)
        self.assertTrue(robot.over_wifi)
        self.assertFalse(link.is_dongle("board"))


if __name__ == "__main__":
    unittest.main()
