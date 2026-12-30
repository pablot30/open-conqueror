"""The live view: what a viewer gets while a recording grows, and that the
server shows it to this computer only. Covers D7 and D9. Against published
recordings and a fake robot: no robot needed."""

import contextlib
import http.client
import io
import json
import os
import tempfile
import threading
import time
import unittest
from pathlib import Path
from unittest import mock

from conq import cli, live, replay

from test_network import FakeCameraBoard, wait_until

ROOT = Path(__file__).resolve().parents[2]
RECORDING = ROOT / "docs" / "test-reports" / "2026-11-20-increment-2" / "logs" / "heading_hold.jsonl"


def line(t: float, direction: str, text: str) -> bytes:
    return json.dumps({"t": t, "dir": direction, "msg": text}).encode() + b"\n"


class Viewer:
    """Puts the updates together as the page does."""

    def __init__(self) -> None:
        self.cursor = live.Cursor()
        self.resets = 0

    def apply(self, update: dict) -> dict:
        if update["reset"]:
            self.resets += 1
            self.series: dict = {}
            self.lanes: dict = {}
            self.events: list = []
            self.left_out = 0
        for key, (times, values) in update["signals"].items():
            t, v = self.series.setdefault(key, ([], []))
            t += times
            v += values
        for title, (start, spans) in update["lanes"].items():
            self.lanes[title] = self.lanes.get(title, [])[:start] + spans
        self.events += update["events"]
        self.left_out += update["events_left_out"]
        return update


class FeedCase(unittest.TestCase):
    def setUp(self) -> None:
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.folder = Path(temp.name)
        self.log = self.folder / "logs" / "a.jsonl"
        self.log.parent.mkdir()
        self.log.write_bytes(b"")

    def feed(self, find=None) -> live.Feed:
        feed = live.Feed(find or (lambda: self.log))
        self.addCleanup(feed.close)
        return feed

    def add(self, data: bytes, log: Path | None = None) -> None:
        with (log or self.log).open("ab") as out:
            out.write(data)


class FeedTests(FeedCase):
    def test_a_viewer_ends_up_with_what_the_replay_shows(self) -> None:
        feed, early, late = self.feed(), Viewer(), Viewer()
        data = RECORDING.read_bytes()
        for start in range(0, len(data), 9_973):  # pieces that end in the middle of lines
            self.add(data[start:start + 9_973])
            feed.poll()
            early.apply(feed.update(early.cursor))
        late.apply(feed.update(late.cursor))  # opens the page at the end
        item = replay.recording(RECORDING)
        for viewer in (early, late):
            self.assertEqual(viewer.lanes, {lane["title"]: lane["spans"] for lane in item["lanes"]})
            self.assertEqual(viewer.events, item["events"])
            for chart in item["charts"]:
                for signal in chart["signals"]:
                    self.assertEqual(viewer.series[signal["key"]], (signal["t"], signal["v"]), signal["key"])
            self.assertEqual(viewer.resets, 1)

    def test_silence_is_counted_and_time_goes_on(self) -> None:
        feed = self.feed()
        feed.poll()
        self.assertIsNone(feed.update(live.Cursor())["quiet"])
        self.add(line(5.0, "rx", "T,1,0,0,0,7400,0"))
        feed.poll()
        time.sleep(0.15)
        update = feed.update(live.Cursor())
        self.assertGreaterEqual(update["quiet"], 0.1)
        self.assertGreaterEqual(update["about"]["duration"], 5.1)

    def test_a_newer_recording_takes_over(self) -> None:
        feed, viewer = self.feed(lambda: live.newest_log(self.folder)), Viewer()
        self.add(line(1.0, "note", "first"))
        with mock.patch.object(live, "LOOK_S", 0):
            feed.poll()
            viewer.apply(feed.update(viewer.cursor))
            second = self.folder / "logs" / "b.jsonl"
            self.add(line(0.5, "note", "second"), second)
            later = self.log.stat().st_mtime + 5
            os.utime(second, (later, later))
            feed.poll()
        viewer.apply(feed.update(viewer.cursor))
        self.assertEqual(([e[2] for e in viewer.events], viewer.resets), (["second"], 2))

    def test_untrusted_recordings_stay_bounded(self) -> None:
        feed = self.feed()
        with mock.patch.object(live, "READ_BYTES", 5_000):
            self.add(b"x" * 50_000 + b"\n" + b"not json\n" + line(1.0, "note", "still here"))
            feed.poll()
        update = feed.update(live.Cursor())
        self.assertEqual([e[2] for e in update["events"]], ["still here"])
        self.assertEqual(update["about"]["skipped"], 2)
        self.add(b"".join(line(2.0, "note", "x") for _ in range(replay.MAX_EVENTS + 5)))
        feed.poll()
        update = feed.update(live.Cursor())
        self.assertEqual((len(update["events"]), update["events_left_out"]), (replay.MAX_EVENTS, 6))


class ServerTests(FeedCase):
    def get(self, server: live.Server, path: str, host: str | None = None) -> http.client.HTTPResponse:
        connection = http.client.HTTPConnection("127.0.0.1", server._http.server_port, timeout=5)
        self.addCleanup(connection.close)
        connection.request("GET", path, headers={"Host": host} if host else {})
        return connection.getresponse()

    def test_it_serves_this_computer_only(self) -> None:
        with live.Server(self.feed()) as server:
            self.assertEqual(server._http.server_address[0], "127.0.0.1")
            page = self.get(server, "/")
            self.assertEqual(page.status, 200)
            html = page.read().decode()
            self.assertIn("connect-src 'self'", html)
            self.assertNotIn("Access-Control-Allow-Origin", page.headers)
            for path, host, status in (("/", "evil.example", 403), ("/updates", "evil.example", 403),
                                       ("/../cli.py", None, 404)):
                self.assertEqual(self.get(server, path, host).status, status, (path, host))

    def test_viewers_hear_that_it_ended(self) -> None:
        self.add(line(1.0, "note", "hello"))
        with live.Server(self.feed()) as server:
            response = self.get(server, "/updates")
            first = json.loads(response.readline().removeprefix(b"data: "))
            self.assertTrue(first["reset"])
        rest = [json.loads(row[6:]) for row in response.read().split(b"\n") if row]
        self.assertEqual([u["ended"] for u in rest][-1], True)


class CommandTests(unittest.TestCase):
    def setUp(self) -> None:
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)
        patch = mock.patch.object(cli, "repo_root", return_value=self.root)
        patch.start()
        self.addCleanup(patch.stop)

    def run_conq(self, *args: str) -> tuple[int, dict]:
        out = io.StringIO()
        with (contextlib.redirect_stdout(out), contextlib.redirect_stderr(io.StringIO()),
              mock.patch("webbrowser.open") as browser):
            code = cli.main([*args, "--json"])
        browser.assert_not_called()
        return code, json.loads(out.getvalue())

    def test_it_watches_records_and_never_moves_the_robot(self) -> None:
        board = FakeCameraBoard()
        self.addCleanup(board.stop)
        code, data = self.run_conq("live", "--port", board.port, "--seconds", "0.6")
        self.assertEqual(code, 0)
        self.assertTrue(wait_until(lambda: b"{S}" in board.received))
        sent = set(board.received.decode().replace("}", "}\n").split())
        self.assertLessEqual(sent, {"{V}", "{S}", "{Heartbeat}"})  # asks its version, and stops at the end
        code, replayed = self.run_conq("replay")  # the latest run
        self.assertEqual([r["name"] for r in replayed["recordings"]], ["live"])
        self.assertGreaterEqual(replayed["recordings"][0]["messages"], data["messages"])

    def test_it_ends_before_the_recording_is_too_long_to_replay(self) -> None:
        board = FakeCameraBoard()
        self.addCleanup(board.stop)
        with mock.patch.object(replay, "MAX_FILE_BYTES", 5_000), mock.patch.object(live, "MARGIN_BYTES", 4_900):
            code, data = self.run_conq("live", "--port", board.port, "--seconds", "20")
            self.assertEqual((code, data["full"]), (0, True))
            self.assertEqual(self.run_conq("replay")[0], 0)

    def test_a_robot_that_is_not_there_leaves_no_recording(self) -> None:
        board = FakeCameraBoard()
        board.stop()
        code, data = self.run_conq("live", "--port", board.port, "--seconds", "1")
        self.assertEqual((code, data["ok"]), (2, False))
        self.assertEqual(list((self.root / "build" / "live").glob("*")), [])

    def test_following_a_test_run_does_not_touch_the_robot(self) -> None:
        log = self.root / "build" / "robot-tests" / "20270101-100000" / "logs" / "stops.jsonl"
        log.parent.mkdir(parents=True)
        writer = threading.Timer(0.3, lambda: log.write_bytes(line(1.0, "rx", "T,1,0,0,0,7400,0")))
        writer.start()  # the test starts after the view
        self.addCleanup(writer.join)
        with mock.patch.object(cli, "Robot", side_effect=AssertionError("connected")), \
                mock.patch.object(live, "LOOK_S", 0.05):
            code, data = self.run_conq("live", "--follow", "--seconds", "1")
        self.assertEqual((code, data["messages"]), (0, 1))


if __name__ == "__main__":
    unittest.main()
