"""The scan (F21): its readings, the map, and `conq scan` against a fake robot
on this computer: no robot needed."""

import unittest
from unittest import mock

from conq import cli, protocol, scan
from conq.scan import Reading

import test_line


def sample(angle: int, distance: int, phase: int = 2) -> str:
    return f"{{A,1,5,{phase},{distance},{distance},{angle}}}"


class ReadingTests(unittest.TestCase):
    def test_a_sample_has_an_angle(self) -> None:  # F21
        found = protocol.parse_mode_sample(["1", "5", "2", "640", "650", "93"])
        assert found is not None
        self.assertEqual((found.angle_deg, found.phase_name), (93, "turning, first half"))
        self.assertIsNone(protocol.parse_mode_sample(["1", "5", "2", "640", "650"]))
        # The other modes have none, whatever a later protocol adds to them.
        other = protocol.parse_mode_sample(["1", "2", "2", "640", "650", "93"])
        assert other is not None
        self.assertIsNone(other.angle_deg)

    def test_readings_leave_out_the_wait_and_mark_missing_echoes(self) -> None:  # F21
        samples = [protocol.ModeSample(0, 5, 1, 500, 500, 0), protocol.ModeSample(1, 5, 2, 0, 500, 3),
                   protocol.ModeSample(2, 2, 2, 500, 500), protocol.ModeSample(3, 5, 3, 700, 700, 200)]
        self.assertEqual(scan.readings(samples), [Reading(3, None), Reading(200, 700)])

    def test_nearest_ignores_one_false_reading(self) -> None:  # F21
        found = [Reading(a, 4000) for a in range(0, 360, 3)]
        self.assertIsNone(scan.nearest(found))
        found[10] = Reading(30, 120)
        self.assertIsNone(scan.nearest(found))
        for i in range(28, 33):
            found[i] = Reading(i * 3, 600)
        self.assertEqual(scan.nearest(found), Reading(90, 600))
        self.assertIsNone(scan.nearest([]))

    def test_directions(self) -> None:  # F21
        for angle, words in ((0, "straight ahead"), (358, "straight ahead"), (90, "90 deg to the left"),
                             (270, "90 deg to the right"), (180, "straight behind"), (-20, "20 deg to the right")):
            self.assertEqual(scan.direction(angle), words)

    def test_the_map_has_left_on_the_left(self) -> None:  # F21
        def where(angle: int) -> tuple[int, int]:
            # Something behind at 1 m sets the scale.
            rows = scan.draw([Reading(angle, 600), Reading(180, 1000)]).splitlines()[:scan.HEIGHT]
            robot = next((row.index("^"), y) for y, row in enumerate(rows) if "^" in row)
            x, y = next((row.index("#"), y) for y, row in enumerate(rows) if "#" in row and y < scan.HEIGHT - 1)
            return x - robot[0], y - robot[1]

        self.assertEqual(where(0), (0, -9))
        x, y = where(90)
        self.assertTrue(x < -10 and y == 0)
        x, y = where(270)
        self.assertTrue(x > 10 and y == 0)
        self.assertEqual(scan.draw([Reading(0, 4000), Reading(3, None)]), "")

    def test_the_map_never_leaves_its_grid(self) -> None:  # F21
        self.assertTrue(scan.draw([Reading(a, 3999) for a in range(-400, 400)]))


class ScanCommandTests(unittest.TestCase):
    setUp = test_line.LineCommandTests.setUp
    run_conq = test_line.LineCommandTests.run_conq
    answer_when = test_line.LineCommandTests.answer_when

    def scan_answering(self, samples: str, result: bytes) -> tuple[int, dict]:
        self.answer_when(rb"\{A,(\d+),5,\d+\}", 3, lambda run_id: samples.encode() + b"{Z," + run_id + result)
        return self.run_conq(["scan"])

    def test_a_scan(self) -> None:  # F21, D4
        samples = "".join(sample(a, 500 if 80 <= a <= 100 else 4000) for a in range(0, 360, 5)) + sample(358, 0, 3)
        code, data = self.scan_answering(samples, b",5,9}")
        self.assertEqual((code, data["result"]), (0, "scanned"))
        self.assertEqual(data["nearest"], {"angle_deg": 90, "distance_mm": 500})
        self.assertEqual(data["readings"][-1], {"angle_deg": 358, "distance_mm": None})
        self.assertLess(self.board.received.index(protocol.NEUTRAL), self.board.received.index(b"{A,"))

    def test_one_that_ends_early_is_a_failure(self) -> None:  # F21, S1
        code, data = self.scan_answering(sample(0, 500), b",5,1}")
        self.assertEqual((code, data["result"], len(data["readings"])), (1, "stopped", 1))

    def test_one_without_echoes_is_a_failure(self) -> None:  # F21
        code, data = self.scan_answering(sample(0, 0), b",5,9}")
        self.assertEqual((code, data["nearest"]), (1, None))

    def test_the_text_for_people(self) -> None:  # F21
        self.answer_when(rb"\{A,(\d+),5,\d+\}", 3, lambda run_id: "".join(
            sample(a, 500) for a in range(80, 101, 5)).encode() + b"{Z," + run_id + b",5,9}")
        with mock.patch("builtins.print") as printed:
            self.assertEqual(cli.main(["scan", "--port", self.board.port]), 0)
        text = printed.call_args[0][0]
        self.assertIn("50 cm from the sensor, 90 deg to the left", text)
        self.assertIn("#", text)


if __name__ == "__main__":
    unittest.main()
