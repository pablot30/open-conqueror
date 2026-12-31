"""The modes that drive by distance (F7, F8, S3): the messages, and `conq
avoid` and `conq follow` against a fake robot on this computer: no robot needed."""

import re
import unittest
from unittest import mock

from conq import cli, protocol

import test_line

RUN = re.compile(rb"\{A,(\d+),(\d+),(\d+)\}")


class ModeMessageTests(unittest.TestCase):
    def test_mode_message(self) -> None:  # F7
        self.assertEqual(protocol.mode_message(7, protocol.MODE_AVOID, 40), b"{A,7,2,40}")
        for run_id, mode, speed in ((0, 2, 40), (256, 2, 40), (1, 1, 40), (1, 6, 40), (1, 2, 19), (1, 2, 51)):
            with self.assertRaises(ValueError):
                protocol.mode_message(run_id, mode, speed)

    def test_parsers(self) -> None:  # F7
        sample = protocol.parse_mode_sample(["5", "2", "4", "1210", "0"])
        assert sample is not None
        self.assertEqual((sample.phase_name, sample.distance_mm, sample.filtered_mm), ("looking left", 1210, 0))
        result = protocol.parse_mode_result(["7", "2", "6"])
        assert result is not None
        self.assertEqual(result.result_name, "boxed in")
        self.assertIsNone(protocol.parse_mode_sample(["1", "2"]))
        self.assertIsNone(protocol.parse_mode_result(["1", "2", "x"]))


class ModeCommandTests(unittest.TestCase):
    setUp = test_line.LineCommandTests.setUp
    run_conq = test_line.LineCommandTests.run_conq
    answer_when = test_line.LineCommandTests.answer_when

    def test_runs_for_its_time_then_stops(self) -> None:  # F7, S3
        self.board.extra = test_line.GYRO_VALID + b"{A,1,2,2,900,900}"
        code, data = self.run_conq(["avoid", "1", "--speed", "30"])
        self.assertEqual(code, 0)
        self.assertGreater(data["phases_s"]["driving"], 0)
        received = self.board.received
        runs = RUN.findall(received)
        self.assertGreaterEqual(len(runs), 7)  # about every 100 ms
        self.assertEqual(set(runs), {(runs[0][0], b"2", b"30")})
        self.assertLess(received.index(protocol.NEUTRAL), received.index(b"{A,"))
        self.assertIn(protocol.STOP, received[received.rindex(b"{A,"):])

    def test_ending_by_itself_is_a_failure(self) -> None:  # F7
        self.answer_when(rb"\{A,(\d+),2,\d+\}", 3, lambda run_id: b"{Z," + run_id + b",2,5}")
        code, data = self.run_conq(["avoid", "10"])
        self.assertEqual((code, data["result"]), (1, "stuck"))

    def test_follow_uses_its_own_mode(self) -> None:  # F8
        self.answer_when(rb"\{A,(\d+),3,\d+\}", 3, lambda run_id: b"{Z," + run_id + b",3,7}")
        code, data = self.run_conq(["follow", "10"])
        self.assertEqual((code, data["mode"], data["result"]), (1, "follow", "lost: nothing to follow"))

    def check_answering(self, report: bytes) -> tuple:
        self.board.extra = test_line.GYRO_VALID
        self.answer_when(rb"\{A,(\d+),4,\d+\}", 3,
                         lambda run_id: b"{Q," + run_id + report + b"}{Z," + run_id + b",4,8}")
        return self.run_conq(["check"])

    def test_check_passes(self) -> None:  # F20
        code, data = self.check_answering(b",0,0,52,55")
        self.assertEqual((code, data["result"]), (0, "checked"))
        self.assertEqual(set(data["parts"].values()), {"passed"})
        self.assertEqual(data["power_percent"], {"left": 52, "right": 55})

    def test_check_names_what_failed(self) -> None:  # F20
        code, data = self.check_answering(b",34,192,0,0")  # bits 1 and 5, and 6 and 7
        self.assertEqual(code, 1)
        self.assertEqual({n for n, s in data["parts"].items() if s == "failed"}, {"gyro", "right line sensor"})
        self.assertEqual({n for n, s in data["parts"].items() if s == "not tested"}, {"left track", "right track"})

    def test_check_that_was_stopped_is_a_failure(self) -> None:  # F20, S1
        self.board.extra = test_line.GYRO_VALID
        self.answer_when(rb"\{A,(\d+),4,\d+\}", 3, lambda run_id: b"{Z," + run_id + b",4,1}")
        code, data = self.run_conq(["check"])
        self.assertEqual((code, data["result"], data["parts"]), (1, "stopped", {}))

    def test_a_silent_robot_is_a_failure(self) -> None:  # F7
        code, data = self.run_conq(["avoid", "0.5"])
        self.assertEqual((code, data["result"]), (1, "it never started"))

    def test_bad_arguments_fail_before_connecting(self) -> None:  # F7
        with mock.patch.object(cli, "connect", side_effect=AssertionError("connected")):
            for argv in (["avoid", "5", "--speed", "60"], ["avoid", "0"]):
                code, data = self.run_conq(argv)
                self.assertEqual(code, 2, argv)
                self.assertFalse(data["ok"])


if __name__ == "__main__":
    unittest.main()
