"""`conq camera` with named directions (#23): words become angles with no robot.

Covers F11: the computer tool points the camera.
"""

import contextlib
import io
import json
import unittest
from unittest import mock

from conq import cli


def run_camera(*argv: str) -> tuple[int, str, str, mock.Mock]:
    """Runs `conq camera ...` against a fake robot: exit code, stdout, stderr, robot."""
    robot = mock.Mock(link_drops=[])
    out, err = io.StringIO(), io.StringIO()
    with mock.patch.object(cli, "connect", return_value=robot), mock.patch.object(cli.time, "sleep"), \
            contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
        code = cli.main(["camera", *argv])
    return code, out.getvalue(), err.getvalue(), robot


class CameraWordTests(unittest.TestCase):
    """F11: each word, its default, combinations and the axis left at the centre."""

    def test_centre_is_straight_ahead(self) -> None:
        self.assertEqual(cli.camera_target(["centre"])[:2], (90, 90))

    def test_each_word_defaults_to_45_degrees(self) -> None:
        up = 90 + 45 * cli.CAMERA_TILT_UP_SIGN
        down = 90 - 45 * cli.CAMERA_TILT_UP_SIGN
        cases = {"left": (135, 90), "right": (45, 90), "up": (90, up), "down": (90, down)}
        for word, angles in cases.items():
            with self.subTest(word=word):
                self.assertEqual(cli.camera_target([word])[:2], angles)

    def test_pan_left_is_above_90(self) -> None:
        # Confirmed on the robot on 2026-11-20 (tests/robot/camera.py sends 135 as left).
        self.assertEqual(cli.CAMERA_PAN_LEFT_SIGN, 1)

    def test_up_and_down_are_opposite(self) -> None:
        up = cli.camera_target(["up", "20"])[1]
        down = cli.camera_target(["down", "20"])[1]
        self.assertEqual(sorted([up, down]), [70, 110])

    def test_degrees_from_the_centre(self) -> None:
        self.assertEqual(cli.camera_target(["left", "30"])[:2], (120, 90))
        self.assertEqual(cli.camera_target(["right", "90"])[:2], (0, 90))
        self.assertEqual(cli.camera_target(["right", "0"])[:2], (90, 90))

    def test_one_pan_and_one_tilt_word_combine(self) -> None:
        pan, tilt, asked = cli.camera_target(["left", "30", "up", "20"])
        self.assertEqual((pan, tilt), (120, 90 + 20 * cli.CAMERA_TILT_UP_SIGN))
        self.assertEqual(asked, [{"word": "left", "degrees": 30}, {"word": "up", "degrees": 20}])
        # Either order, and the default for a word without degrees.
        self.assertEqual(cli.camera_target(["down", "right"])[:2], (45, 90 - 45 * cli.CAMERA_TILT_UP_SIGN))

    def test_an_axis_not_named_goes_to_the_centre(self) -> None:
        self.assertEqual(cli.camera_target(["right", "30"])[1], 90)
        self.assertEqual(cli.camera_target(["up", "30"])[0], 90)

    def test_words_ignore_case(self) -> None:
        self.assertEqual(cli.camera_target(["LEFT", "10"])[:2], (100, 90))

    def test_two_angles_still_work(self) -> None:
        self.assertEqual(cli.camera_target(["60", "120"]), (60, 120, []))


class CameraErrorTests(unittest.TestCase):
    """F11: words that can't be right are errors, before anything is sent."""

    def test_bad_words(self) -> None:
        bad = [["left", "right"], ["up", "down"], ["left", "left"], ["left", "10", "right", "10"],
               ["left", "91"], ["up", "-1"], ["sideways"], ["centre", "left"], ["left", "centre"],
               ["90"], ["90", "90", "90"], ["90", "left"], ["181", "90"], ["90", "-1"], ["left", "1.5"]]
        for words in bad:
            with self.subTest(words=words), self.assertRaises(ValueError):
                cli.camera_target(words)

    def test_error_exits_2_without_connecting(self) -> None:
        for argv in (["left", "right"], ["up", "91"], ["nowhere"]):
            with self.subTest(argv=argv):
                code, out, err, robot = run_camera(*argv)
                self.assertEqual(code, 2)
                self.assertIn("conq:", err)
                robot.send.assert_not_called()

    def test_error_with_json(self) -> None:
        code, out, _, _ = run_camera("left", "right", "--json")
        self.assertEqual(code, 2)
        data = json.loads(out)
        self.assertFalse(data["ok"])
        self.assertIn("pan", data["error"])


class CameraCommandTests(unittest.TestCase):
    """F11: the command sends {P,pan,tilt[,speed]} and reports where the camera points."""

    def test_named_command_sends_angles_and_prints_words(self) -> None:
        code, out, _, robot = run_camera("left", "30")
        self.assertEqual(code, 0)
        robot.send.assert_called_once_with(b"{P,120,90}")
        self.assertEqual(out.strip(), "Camera points left 30° (pan 120, tilt 90).")

    def test_combined_output_names_both_axes(self) -> None:
        _, out, _, robot = run_camera("right", "up", "20")
        tilt = 90 + 20 * cli.CAMERA_TILT_UP_SIGN
        robot.send.assert_called_once_with(f"{{P,45,{tilt}}}".encode())
        self.assertEqual(out.strip(), f"Camera points right 45°, up 20° (pan 45, tilt {tilt}).")

    def test_centre_output(self) -> None:
        _, out, _, robot = run_camera("centre")
        robot.send.assert_called_once_with(b"{P,90,90}")
        self.assertEqual(out.strip(), "Camera points straight ahead (pan 90, tilt 90).")

    def test_json_names_words_and_angles(self) -> None:
        code, out, _, _ = run_camera("left", "30", "up", "20", "--speed", "50", "--json")
        self.assertEqual(code, 0)
        self.assertEqual(json.loads(out), {
            "ok": True, "words": [{"word": "left", "degrees": 30}, {"word": "up", "degrees": 20}],
            "pan": 120, "tilt": 90 + 20 * cli.CAMERA_TILT_UP_SIGN, "speed": 50})

    def test_speed_works_with_every_form(self) -> None:
        for argv, message in ((["centre"], b"{P,90,90,0}"), (["right", "10"], b"{P,80,90,0}"),
                              (["60", "120"], b"{P,60,120,0}")):
            with self.subTest(argv=argv):
                _, _, _, robot = run_camera(*argv, "--speed", "0")
                robot.send.assert_called_once_with(message)

    def test_precise_angles_are_described_in_words(self) -> None:
        _, out, _, robot = run_camera("135", "90", "--json")
        robot.send.assert_called_once_with(b"{P,135,90}")
        self.assertEqual(json.loads(out)["words"], [])
        _, out, _, _ = run_camera("135", "90")
        self.assertEqual(out.strip(), "Camera points left 45° (pan 135, tilt 90).")

    def test_help_explains_pan_tilt_and_the_viewpoint(self) -> None:
        out = io.StringIO()
        with contextlib.redirect_stdout(out), self.assertRaises(SystemExit):
            cli.main(["camera", "--help"])
        text = out.getvalue()
        for phrase in ("Pan turns the camera left and right", "tilt nods it up and down",
                       "seen from behind the robot", "straight ahead", "conq camera left 30 up 20"):
            self.assertIn(phrase, text)


if __name__ == "__main__":
    unittest.main()
