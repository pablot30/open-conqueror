"""Moves (F19, S3, S7): the move messages, and `conq turn` and `conq straight`
against a fake robot on this computer: no robot needed."""

import json
import re
import threading
import time
import unittest
from unittest import mock

from conq import cli, link, protocol

from test_network import FakeCameraBoard, wait_until

GYRO_VALID = b"{G,0,0,0,500,0,0,0}"
GYRO_INIT = b"{G,0,0,1,0,1,0,0}"  # what the robot sent just after a restart, 2026-12-29
MOVE = re.compile(rb"\{M,(\d+),(\d+),(-?\d+),(-?\d+)\}")


class FakeMover:
    """Watches what conq sends to a fake camera board and answers a move like
    the firmware: {R,id,result,turned} once, after a number of resends."""

    def __init__(self, board: FakeCameraBoard, result: int | None, turned_cdeg: int = 9012,
                 after_resends: int = 5) -> None:
        self.board = board
        self.result = result  # None: never answer
        self.turned_cdeg = turned_cdeg
        self.after_resends = after_resends
        self.resend_times: list[float] = []
        self.moves: list[tuple[int, int, int, int]] = []
        self._seen = 0
        self._running = True
        self._thread = threading.Thread(target=self._watch, daemon=True)
        self._thread.start()

    def _watch(self) -> None:
        answered = False
        while self._running:
            found = MOVE.findall(self.board.received)
            for fields in found[self._seen:]:
                self.moves.append(tuple(int(f) for f in fields))  # type: ignore[arg-type]
                self.resend_times.append(time.monotonic())
            self._seen = len(found)
            if (not answered and self.result is not None and self._seen >= self.after_resends
                    and self.board.client is not None):
                move_id = self.moves[-1][0]
                self.board.send(f"{{R,{move_id},{self.result},{self.turned_cdeg}}}".encode("ascii"))
                answered = True
            time.sleep(0.005)

    def stop(self) -> None:
        self._running = False
        self._thread.join(timeout=1)


class MoveMessageTests(unittest.TestCase):
    def test_turn_and_straight_messages(self) -> None:  # F19
        self.assertEqual(protocol.turn_message(7, -90, 45), b"{M,7,1,-90,45}")
        self.assertEqual(protocol.turn_message(255, 720, 180), b"{M,255,1,720,180}")
        self.assertEqual(protocol.straight_message(1, 30, 2.0), b"{M,1,2,20,30}")
        self.assertEqual(protocol.straight_message(1, -100, 10), b"{M,1,2,100,-100}")
        self.assertEqual(protocol.straight_message(1, 5, 0.1), b"{M,1,2,1,5}")

    def test_moves_outside_the_firmwares_limits_are_refused(self) -> None:  # F19
        bad = [lambda: protocol.turn_message(0, 90, 90), lambda: protocol.turn_message(256, 90, 90),
               lambda: protocol.turn_message(1, 0, 90), lambda: protocol.turn_message(1, 721, 90),
               lambda: protocol.turn_message(1, -721, 90), lambda: protocol.turn_message(1, 90, 9),
               lambda: protocol.turn_message(1, 90, 181), lambda: protocol.straight_message(1, 0, 1),
               lambda: protocol.straight_message(1, 101, 1), lambda: protocol.straight_message(1, 30, 0.04),
               lambda: protocol.straight_message(1, 30, 10.1), lambda: protocol.move_message(1, 3, 1, 1)]
        for make in bad:
            with self.assertRaises(ValueError):
                make()

    def test_parse_move_result(self) -> None:  # F19, S7
        result = protocol.parse_move_result(["12", "2", "-512"])
        assert result is not None
        self.assertEqual((result.move_id, result.result_name, result.turned_cdeg), (12, "stuck", -512))
        self.assertFalse(result.done)
        self.assertEqual(result.to_dict(), {"id": 12, "result": 2, "result_name": "stuck", "turned_deg": -5.12})
        self.assertEqual(protocol.parse_move_result(["1", "1", "9012"]).describe(), "done, turned +90.1 deg")
        names = [protocol.MoveResult(1, r, 0).result_name for r in range(1, 6)]
        self.assertEqual(names, ["done", "stuck", "stopped", "no gyro", "timed out"])
        for bad in (["1", "1"], ["1", "1", "x"], ["1", "1", "2", "3"]):
            self.assertIsNone(protocol.parse_move_result(bad))

    def test_ids_change_with_every_move(self) -> None:  # S1: a late resend can't repeat an old move
        robot = object.__new__(link.Robot)
        robot._move_id = 254
        self.assertEqual([robot.next_move_id() for _ in range(3)], [255, 1, 2])


class MoveCommandTests(unittest.TestCase):
    def setUp(self) -> None:
        self.board = FakeCameraBoard()
        self.board.extra = GYRO_VALID
        self.addCleanup(self.board.stop)

    def run_conq(self, argv: list[str]) -> tuple[int, dict]:
        with mock.patch("builtins.print") as printed:
            code = cli.main(argv + ["--port", self.board.port, "--json"])
        return code, json.loads(printed.call_args[0][0])

    def fake(self, **kwargs) -> FakeMover:
        mover = FakeMover(self.board, **kwargs)
        self.addCleanup(mover.stop)
        return mover

    def test_turn_resends_until_its_result_arrives(self) -> None:  # F19, S3
        mover = self.fake(result=1, turned_cdeg=8950, after_resends=6)
        code, data = self.run_conq(["turn", "-90", "--rate", "45"])
        self.assertEqual(code, 0)
        self.assertEqual(data["result"]["result_name"], "done")
        self.assertEqual(data["result"]["turned_deg"], 89.5)
        # A neutral first, then the same move again and again.
        received = self.board.received
        self.assertLess(received.index(protocol.NEUTRAL), received.index(b"{M,"))
        self.assertGreaterEqual(len(mover.moves), 6)
        self.assertEqual({m[1:] for m in mover.moves}, {(1, -90, 45)})
        self.assertEqual(len({m[0] for m in mover.moves}), 1)
        gaps = [b - a for a, b in zip(mover.resend_times, mover.resend_times[1:])]
        self.assertLess(max(gaps), 0.2)  # well inside the 300 ms link timeout

    def test_straight_sends_tenths_and_percent(self) -> None:  # F19
        mover = self.fake(result=1, turned_cdeg=-30, after_resends=2)
        code, data = self.run_conq(["straight", "-40", "1.5"])
        self.assertEqual(code, 0)
        self.assertEqual(mover.moves[0][1:], (2, 15, -40))
        self.assertEqual(data["command"], {"move": "straight", "percent": -40, "seconds": 1.5})

    def test_a_move_waits_until_the_gyro_has_calibrated(self) -> None:  # F19, F13
        # Over USB, opening the port restarts the robot: telemetry comes before the gyro is ready.
        for argv in (["turn", "90"], ["straight", "30", "1"]):
            with self.subTest(argv[0]):
                self.board.extra = GYRO_INIT
                self.board.received = b""
                sent_early: list[bool] = []

                def calibrated() -> None:
                    sent_early.append(b"{M," in self.board.received)
                    self.board.extra = GYRO_VALID

                timer = threading.Timer(0.6, calibrated)
                self.addCleanup(timer.cancel)
                timer.start()
                mover = self.fake(result=1, after_resends=2)
                code, _ = self.run_conq(argv)
                mover.stop()
                self.assertEqual(code, 0)
                self.assertEqual(sent_early, [False])

    def test_no_move_is_sent_without_a_gyro(self) -> None:  # F19
        self.board.extra = GYRO_INIT
        with mock.patch.object(link, "GYRO_READY_S", 0.4):
            code, data = self.run_conq(["turn", "90"])
        self.assertNotEqual(code, 0)
        self.assertFalse(data["ok"])
        self.assertIn("gyro", data["error"])
        self.assertNotIn(b"{M,", self.board.received)

    def test_a_stuck_turn_is_a_failure(self) -> None:  # S7
        self.fake(result=2, turned_cdeg=120, after_resends=3)
        code, data = self.run_conq(["turn", "90"])
        self.assertEqual(code, 1)
        self.assertFalse(data["ok"])
        self.assertEqual(data["result"]["result_name"], "stuck")

    def test_a_result_for_another_id_is_not_ours(self) -> None:  # S1
        mover = self.fake(result=None)
        with mock.patch.object(link, "STRAIGHT_EXTRA_S", 0.5):
            robot = link.Robot(self.board.port)
            self.addCleanup(robot.close)
            robot.wait_until_ready()
            stale = (robot._move_id % 255) + 2  # not the id the next move gets
            self.board.send(f"{{R,{stale},1,0}}".encode("ascii"))
            self.assertIsNone(robot.straight(30, 0.2))
        self.assertTrue(mover.moves)

    def test_no_result_in_time_sends_a_stop(self) -> None:  # S1, S3
        self.fake(result=None)
        with mock.patch.object(link, "TURN_TIMEOUT_S", 0.5):
            started = time.monotonic()
            code, data = self.run_conq(["turn", "45"])
        self.assertEqual(code, 1)
        self.assertIsNone(data["result"])
        self.assertIn("stop", data["error"])
        self.assertLess(time.monotonic() - started, 3.0)
        after_moves = self.board.received[self.board.received.rindex(b"{M,"):]
        self.assertIn(protocol.STOP, after_moves)

    def test_bad_arguments_fail_before_connecting(self) -> None:  # F19
        with mock.patch.object(cli, "connect", side_effect=AssertionError("connected")):
            for argv in (["turn", "0"], ["turn", "90", "--rate", "200"], ["straight", "0", "1"],
                         ["straight", "50", "20"]):
                code, data = self.run_conq(argv)
                self.assertEqual(code, 2, argv)
                self.assertFalse(data["ok"])


if __name__ == "__main__":
    unittest.main()
