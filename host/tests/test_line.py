"""Line tracking (F6, T5, S3): the messages, and `conq line` and `conq
calibration` against a fake robot on this computer: no robot needed."""

import json
import re
import threading
import time
import unittest
from unittest import mock

from conq import cli, protocol

from test_network import FakeCameraBoard

GYRO_VALID = b"{G,0,0,0,500,0,0,0}"
CALIBRATION = b"{C,1,210,205,95,800,810,690,300,310,190}"
LINE = re.compile(rb"\{L,(\d+),(\d+)\}")


class LineMessageTests(unittest.TestCase):
    def test_line_message(self) -> None:  # F6
        self.assertEqual(protocol.line_message(7, 35), b"{L,7,35}")
        for line_id, speed in ((0, 35), (256, 35), (1, 14), (1, 61)):
            with self.assertRaises(ValueError):
                protocol.line_message(line_id, speed)

    def test_position_from_a_sample(self) -> None:  # F6
        def position(left: int, middle: int, right: int) -> float | None:
            sample = protocol.parse_line_sample(["1", "5", "-20", str(left), str(middle), str(right)])
            assert sample is not None
            return sample.position_mm

        self.assertEqual(position(0, 100, 0), 0)
        self.assertEqual(position(100, 0, 0), 13)
        self.assertEqual(position(0, 100, 100), -6.5)
        self.assertIsNone(position(0, 0, 0))
        self.assertIsNone(position(100, 100, 90))

    def test_parsers_refuse_anything_else(self) -> None:
        self.assertIsNone(protocol.parse_line_sample(["1", "2"]))
        self.assertIsNone(protocol.parse_line_result(["1", "x"]))
        self.assertIsNone(protocol.parse_calibration(["1"] * 9))

    def test_calibration(self) -> None:  # T5
        c = protocol.parse_calibration(protocol.parse_message(CALIBRATION.decode()[1:-1])[1])
        assert c is not None
        self.assertEqual((c.stored, c.floor, c.line, c.now),
                         (True, [210, 205, 95], [800, 810, 690], [300, 310, 190]))


class LineCommandTests(unittest.TestCase):
    def setUp(self) -> None:
        self.board = FakeCameraBoard()
        self.board.extra = GYRO_VALID
        self.addCleanup(self.board.stop)

    def run_conq(self, argv: list[str]) -> tuple[int, dict]:
        with mock.patch("builtins.print") as printed:
            code = cli.main(argv + ["--port", self.board.port, "--json"])
        return code, json.loads(printed.call_args[0][0])

    def answer_when(self, pattern: bytes, times: int, answer) -> None:
        def watch() -> None:
            end = time.monotonic() + 5
            while time.monotonic() < end:
                found = re.findall(pattern, self.board.received)
                if len(found) >= times:
                    self.board.send(answer(found[-1]))
                    return
                time.sleep(0.005)

        thread = threading.Thread(target=watch, daemon=True)
        thread.start()
        self.addCleanup(thread.join, 1)

    def test_line_resends_for_its_time_then_stops(self) -> None:  # F6, S3
        self.board.extra = GYRO_VALID + b"{L,1,5,3,0,100,0}"
        code, data = self.run_conq(["line", "1", "--speed", "30"])
        self.assertEqual(code, 0)
        self.assertGreater(data["following_s"], 0)
        runs = LINE.findall(self.board.received)
        self.assertGreaterEqual(len(runs), 7)  # about every 100 ms
        self.assertEqual({r for r in runs}, {(runs[0][0], b"30")})
        received = self.board.received
        self.assertLess(received.index(protocol.NEUTRAL), received.index(b"{L,"))
        self.assertIn(protocol.STOP, received[received.rindex(b"{L,"):])

    def test_a_lost_line_is_a_failure(self) -> None:  # F6
        self.answer_when(rb"\{L,(\d+),\d+\}", 3, lambda line_id: b"{F," + line_id + b",2}")
        code, data = self.run_conq(["line", "10"])
        self.assertEqual(code, 1)
        self.assertEqual(data["result"], "line lost")

    def test_calibration_command(self) -> None:  # T5
        self.answer_when(rb"\{C\}", 1, lambda _: CALIBRATION)
        code, data = self.run_conq(["calibration"])
        self.assertEqual(code, 0)
        self.assertEqual(data["calibration"]["line"], [800, 810, 690])

    def test_bad_arguments_fail_before_connecting(self) -> None:  # F6
        with mock.patch.object(cli, "connect", side_effect=AssertionError("connected")):
            for argv in (["line", "5", "--speed", "90"], ["line", "0"]):
                code, data = self.run_conq(argv)
                self.assertEqual(code, 2, argv)
                self.assertFalse(data["ok"])


if __name__ == "__main__":
    unittest.main()
