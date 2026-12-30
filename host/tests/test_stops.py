"""Whatever ends a drive, conq leaves the robot stopped (S1) and never lets the
link go quiet while it drives (S3). Against a fake robot on this computer: no
robot needed."""

import contextlib
import io
import json
import tempfile
import time
import unittest
from pathlib import Path
from unittest import mock

from conq import cli, link, protocol, robottest
from conq.shell import Shell

from test_network import FakeCameraBoard, wait_until

LINK_TIMEOUT_S = 0.3  # the firmware stops the robot after this long without a command (S3)


class FakeRobotCase(unittest.TestCase):
    def setUp(self) -> None:
        self.board = FakeCameraBoard()
        self.addCleanup(self.board.stop)

    def open(self) -> link.Robot:
        robot = link.Robot(self.board.port)
        self.addCleanup(robot.close)
        return robot

    def sent(self, robot: link.Robot) -> list[str]:
        return [m.body for m in robot.messages if m.direction == "tx"]

    def interrupt_after(self, robot: link.Robot, kind: str, error: type[BaseException] = KeyboardInterrupt) -> None:
        """Raises the error, as Ctrl+C would, once the third message of this kind has gone."""
        seen = []

        def watch(message: link.Message) -> None:
            if message.direction == "tx" and message.body.startswith(kind + ",") and message.body != "D,0,0":
                seen.append(message)
                if len(seen) == 3:
                    raise error()

        robot.on_message = watch

    def assert_ends_stopped(self) -> None:
        """The fake robot got a stop, and no command to move after it."""
        self.assertTrue(wait_until(lambda: protocol.STOP in self.board.received))
        time.sleep(0.15)  # longer than the resend period
        commands = self.board.received.replace(b"{Heartbeat}", b"")
        self.assertTrue(commands.endswith(protocol.STOP), commands[-60:])


class StopTests(FakeRobotCase):
    def test_a_drive_is_neutral_then_resends_then_a_stop(self) -> None:  # S1, S3
        robot = self.open()
        robot.drive_for(40, -30, 0.6)
        sent = self.sent(robot)
        self.assertEqual((sent[0], sent[-1]), ("D,0,0", "S"))
        self.assertEqual(set(sent[1:-1]), {"D,40,-30"})
        times = [m.t for m in robot.messages if m.direction == "tx"]
        self.assertLess(max(b - a for a, b in zip(times, times[1:])), LINK_TIMEOUT_S)
        self.assert_ends_stopped()

    def test_a_speed_out_of_range_sends_nothing(self) -> None:  # S1
        robot = self.open()
        with self.assertRaises(ValueError):
            robot.drive_for(101, 0, 1.0)
        self.assertEqual(self.sent(robot), [])

    def test_an_interrupted_drive_stops(self) -> None:  # S1
        for error in (KeyboardInterrupt, RuntimeError):
            with self.subTest(error=error.__name__):
                robot = self.open()
                self.interrupt_after(robot, "D", error)
                with self.assertRaises(error):
                    robot.drive_for(40, 40, 5.0)
                self.assertEqual(self.sent(robot)[-1], "S")

    def test_interrupted_line_tracking_stops_even_if_told_to_go_quiet(self) -> None:  # S1, F6
        robot = self.open()
        self.interrupt_after(robot, "L")
        with self.assertRaises(KeyboardInterrupt):
            robot.follow_line(35, 5.0, stop=False)
        self.assertEqual(self.sent(robot)[-1], "S")

    def test_ctrl_c_in_the_shell_stops_the_drive_and_keeps_the_shell(self) -> None:  # S1
        for command in ("go f 40 5", "drive 40 40 5"):
            with self.subTest(command=command), contextlib.redirect_stdout(io.StringIO()):
                robot = self.open()
                shell = Shell(robot)
                self.interrupt_after(robot, "D")
                self.assertFalse(shell.onecmd(command))
                self.assertEqual(self.sent(robot)[-1], "S")

    def test_stop_in_the_shell(self) -> None:  # S1
        robot = self.open()
        Shell(robot).onecmd("stop")
        self.assertEqual(self.sent(robot), ["S"])

    def test_conq_stop(self) -> None:  # S1
        with mock.patch("builtins.print") as printed:
            self.assertEqual(cli.main(["stop", "--port", self.board.port, "--json"]), 0)
        self.assertTrue(json.loads(printed.call_args[0][0])["ok"])
        self.assert_ends_stopped()

    def test_a_move_interrupted_on_the_command_line_stops(self) -> None:  # S1, F19
        self.board.extra = b"{G,0,0,0,500,0,0,0}"  # a valid gyro
        real = link.Robot

        def connect(*args, **kwargs) -> link.Robot:
            robot = real(*args, **kwargs)
            self.interrupt_after(robot, "M")
            return robot

        with mock.patch.object(cli, "Robot", connect), mock.patch("builtins.print"):
            with contextlib.suppress(KeyboardInterrupt):
                cli.main(["turn", "90", "--port", self.board.port, "--json"])
        self.assertIn(b"{M,", self.board.received)
        self.assert_ends_stopped()


class RobotTestStopTests(FakeRobotCase):
    """A robot test that crashes or is interrupted while the robot drives."""

    def run_with(self, error: type[BaseException] | None) -> dict:
        def run(t: robottest.Context) -> None:
            t.robot.drive_for(40, 40, 0.2, stop=False)
            if error is not None:
                raise error("on purpose")
            t.check("drove", True)

        test = robottest.RobotTest("made_up", Path("made_up.py"), ["S1"], True, "", "", run)
        with tempfile.TemporaryDirectory() as folder, contextlib.redirect_stderr(io.StringIO()):
            return robottest.run_test(test, self.board.port, Path(folder) / "log.jsonl", {}, interactive=False)

    def test_the_robot_is_stopped_however_the_test_ends(self) -> None:  # S1
        for error, status in ((None, "passed"), (RuntimeError, "failed"), (KeyboardInterrupt, "failed")):
            with self.subTest(error=error):
                self.board.received = b""
                self.assertEqual(self.run_with(error)["status"], status)
                self.assertIn(b"{D,40,40}", self.board.received)
                self.assert_ends_stopped()


if __name__ == "__main__":
    unittest.main()
