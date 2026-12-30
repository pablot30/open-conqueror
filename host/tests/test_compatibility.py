"""conq with a robot, or a recording, of another protocol version (D4)."""

import contextlib
import io
import json
import unittest
from collections import Counter
from pathlib import Path

from conq import cli, link, protocol
from test_network import FakeCameraBoard

REPORTS = Path(__file__).resolve().parents[2] / "docs" / "test-reports"
PARSERS = {"T": protocol.parse_telemetry, "H": protocol.parse_health, "G": protocol.parse_sensors,
           "K": protocol.parse_ir, "R": protocol.parse_move_result, "L": protocol.parse_line_sample,
           "F": protocol.parse_line_result, "C": protocol.parse_calibration, "V": protocol.reported_protocol}


class RecordingTests(unittest.TestCase):
    def test_every_message_of_the_published_recordings_is_still_read(self) -> None:
        protocols = Counter()
        for path in REPORTS.glob("*/logs/*.jsonl"):
            for line in path.read_text(encoding="utf-8").splitlines():
                row = json.loads(line)
                if row["dir"] != "rx":
                    continue
                kind, values = protocol.parse_message(row["msg"])
                parsed = PARSERS[kind](values)
                self.assertIsNotNone(parsed, f"{path.name}: {row['msg']}")
                if kind == "V":
                    protocols[parsed] += 1
        self.assertEqual(set(protocols), {1, 8})

    def test_values_of_each_protocol_that_changed_a_message(self) -> None:
        def telemetry(text: str) -> tuple:
            m = protocol.parse_telemetry(text.split(","))
            assert m is not None
            return m.battery_mv, m.faults, m.longest_frame_us, m.battery_status

        self.assertEqual(telemetry("1200,1,-91,182,7600,1,412"), (7600, 1, 412, None))  # protocol 1
        self.assertEqual(telemetry("1200,1,-91,182,7600,1,412,2"), (7600, 1, 412, 2))  # 2 to 7
        self.assertEqual(telemetry("1200,1,-91,182,7600,1"), (7600, 1, None, None))  # from 8

    def test_fields_added_by_a_later_protocol_are_ignored(self) -> None:
        for kind, text in {"T": "1,1,9,9,7600,0", "G": "100,5,0,605,0,1,-12", "K": "65280,69,0", "R": "7,1,9000",
                           "L": "5,5,-3,0,80,10", "F": "7,2", "C": "1,1,2,3,4,5,6,7,8,9"}.items():
            values = text.split(",")
            now = PARSERS[kind](values)
            self.assertIsNotNone(now)
            self.assertEqual(PARSERS[kind](values + ["1", "2", "3"]), now, kind)
            self.assertIsNone(PARSERS[kind](values[:1]), kind)


class VersionTests(unittest.TestCase):
    def test_reported_protocol(self) -> None:
        self.assertEqual(protocol.reported_protocol(["0.1.0", "abc1234"]), 1)
        self.assertEqual(protocol.reported_protocol(["0.1.0", "abc1234", "8"]), 8)
        self.assertEqual(protocol.reported_protocol(["0.1.0", "abc1234", "8", "new"]), 8)
        self.assertIsNone(protocol.reported_protocol(["0.1.0", "abc1234", "x"]))

    def test_note_only_when_the_versions_differ(self) -> None:
        self.assertIsNone(protocol.protocol_note(None))
        self.assertIsNone(protocol.protocol_note(protocol.PROTOCOL_VERSION))
        self.assertIn("Update conq", protocol.protocol_note(protocol.PROTOCOL_VERSION + 1) or "")
        self.assertIn("Flash the current firmware", protocol.protocol_note(protocol.PROTOCOL_VERSION - 1) or "")


class RobotTests(unittest.TestCase):
    def open(self, version: int) -> link.Robot:
        self.board = FakeCameraBoard()
        self.board.protocol = version
        self.addCleanup(self.board.stop)
        robot = link.Robot(self.board.port)
        self.addCleanup(robot.close)
        robot.wait_until_ready()
        return robot

    def test_every_recording_holds_the_robots_version(self) -> None:
        robot = self.open(8)  # over Wi-Fi the robot doesn't say it by itself
        self.assertTrue(robot.wait_for(lambda: robot.protocol_version == 8, 2.0))
        self.assertEqual([m.body for m in robot.received(kind="V")], ["V,0.1.0,abc1234,8"])

    def test_the_difference_is_reported(self) -> None:
        robot = self.open(protocol.PROTOCOL_VERSION + 1)
        self.assertTrue(robot.wait_for(lambda: robot.protocol_version, 2.0))
        reported = robot.link_summary()["protocol"]
        self.assertEqual(reported["robot"], protocol.PROTOCOL_VERSION + 1)
        self.assertIn("Update conq", reported["note"])

    def test_the_note_stays_out_of_json_output(self) -> None:
        self.board = FakeCameraBoard()
        self.board.protocol = protocol.PROTOCOL_VERSION + 1
        self.addCleanup(self.board.stop)
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            code = cli.main(["version", "--json", "--port", self.board.port])
        self.assertEqual(code, 0)
        self.assertEqual(json.loads(out.getvalue())["link"]["protocol"]["robot"], protocol.PROTOCOL_VERSION + 1)
        self.assertIn("Update conq", err.getvalue())


if __name__ == "__main__":
    unittest.main()
