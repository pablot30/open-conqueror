"""The replay page's data: what a recording decodes to, and that untrusted
recordings can't break it. Covers D8 and D9."""

import contextlib
import csv
import io
import json
import re
import tempfile
import unittest
from pathlib import Path
from unittest import mock

from conq import cli, modes, protocol, replay

ROOT = Path(__file__).resolve().parents[2]
INCREMENT_2 = ROOT / "docs" / "test-reports" / "2026-11-20-increment-2"


def lines(*rows: tuple[float, str, str]) -> str:
    return "".join(json.dumps({"t": t, "dir": d, "msg": m}) + "\n" for t, d, m in rows)


class ReplayCase(unittest.TestCase):
    def setUp(self) -> None:
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.folder = Path(temp.name) / "run"
        (self.folder / "logs").mkdir(parents=True)

    def record(self, text: str, name: str = "drive") -> Path:
        path = self.folder / "logs" / f"{name}.jsonl"
        path.write_text(text, encoding="utf-8")
        return path

    def decode(self, *rows: tuple[float, str, str]) -> dict:
        return replay.recording(self.record(lines(*rows)))


def signal(item: dict, key: str) -> list:
    return next(s for c in item["charts"] for s in c["signals"] if s["key"] == key)["v"]


def lane(item: dict, title: str) -> list:
    return next(row for row in item["lanes"] if row["title"] == title)["spans"]


class DecodeTests(ReplayCase):
    def test_telemetry_becomes_signals_and_states(self) -> None:
        item = self.decode((1.0, "rx", "T,100,0,0,0,7400,0"), (1.1, "rx", "T,200,1,85,-77,7300,0"),
                           (1.2, "rx", "T,300,1,85,-77,7300,0"))
        self.assertEqual(signal(item, "right_pwm"), [0, -77, -77])
        self.assertEqual(signal(item, "battery_v"), [7.4, 7.3, 7.3])
        self.assertEqual([s[2] for s in lane(item, "Robot")], ["standby", "driving"])
        self.assertEqual(lane(item, "Robot")[1][:2], [1.1, 1.2])

    def test_heading_goes_on_past_360(self) -> None:
        item = self.decode((1.0, "rx", "G,35900,0,0"), (1.25, "rx", "G,100,0,0"), (1.5, "rx", "G,35800,0,0"))
        self.assertEqual(signal(item, "turned_deg"), [0, 2, -1])

    def test_values_the_robot_marks_invalid_are_gaps_not_zeros(self) -> None:
        item = self.decode((1.0, "rx", "G,0,0,0,500,0"), (1.25, "rx", "G,0,0,1,500,2"), (1.5, "rx", "G,0,0,0,0,3"))
        self.assertEqual(signal(item, "distance_cm"), [50, None, None])
        self.assertEqual(signal(item, "turned_deg"), [0, None, 0])

    def test_battery_readings_marked_invalid_are_gaps(self) -> None:
        item = self.decode((1.0, "rx", "T,1,0,0,0,7400,0"), (1.1, "rx", "H,0,900,3,2"), (1.2, "rx", "T,1,0,0,0,9900,0"),
                           (1.3, "rx", "H,0,900,0,4"), (1.4, "rx", "T,1,0,0,0,7300,0"))
        self.assertEqual(signal(item, "battery_v"), [7.4, None, 7.3])
        item = self.decode((1.0, "rx", "T,1,0,0,0,7400,0,332,0"), (1.1, "rx", "T,1,0,0,0,7400,0,332,2"))  # protocol 7
        self.assertEqual(signal(item, "battery_v"), [7.4, None])

    def test_silence_breaks_the_line_and_the_lane(self) -> None:
        item = self.decode((1.0, "rx", "T,1,0,0,0,7400,0"), (9.0, "rx", "T,1,0,0,0,7400,0"))
        self.assertEqual(signal(item, "battery_v"), [7.4, None, 7.4])
        self.assertEqual(len(lane(item, "Robot")), 2)

    def test_resent_commands_are_one_span(self) -> None:
        item = self.decode((1.0, "tx", "D,0,0"), (1.1, "tx", "D,40,40"), (1.2, "tx", "D,40,40"), (1.3, "tx", "S"),
                           (5.0, "tx", "D,40,40"))
        self.assertEqual([s[2] for s in lane(item, "Command")],
                         ["neutral", "drive 40% / 40%", "stop", "drive 40% / 40%"])
        self.assertEqual([e[2] for e in item["events"]], ["Stop sent"])

    def test_faults_are_events_when_they_start_and_end(self) -> None:
        item = self.decode(*((1 + i / 10, "rx", f"T,1,0,0,0,7000,{f}") for i, f in enumerate([0, 2, 2, 16, 0])))
        self.assertEqual([e[2] for e in item["events"]],
                         ["Fault: battery low", "Fault: unknown fault 16", "Faults cleared"])

    def test_line_tracking(self) -> None:
        item = self.decode((1.0, "tx", "L,7,35"), (1.1, "rx", "L,1,5,0,10,90,20"), (1.2, "rx", "F,7,2"))
        self.assertEqual(signal(item, "line_middle"), [90])
        self.assertEqual(lane(item, "Line tracking")[0][2], "following")
        self.assertEqual(item["events"][-1][2], "Line tracking ended: line lost")

    def test_messages_it_does_not_know_are_counted(self) -> None:
        item = self.decode((1.0, "rx", "Q,1"), (1.1, "rx", "Q,2"), (1.2, "rx", "T,broken"))
        self.assertEqual(item["unknown"], {"from the robot: Q": 2, "from the robot: T": 1})


    def test_a_recording_from_a_newer_protocol_says_so(self) -> None:  # D4
        for number, newer in ((modes.READS_PROTOCOL, False), (modes.READS_PROTOCOL + 1, True)):
            item = self.decode((1.0, "rx", f"V,0.1.0,abc1234,{number}"))
            self.assertEqual(item["newer_protocol"], newer)
        for old in ("V,0.1.0,abc1234", "V,0.1.0,abc1234,x", "T,1,0,0,0,7400,0"):
            self.assertFalse(self.decode((1.0, "rx", old))["newer_protocol"])


class NewModeTests(ReplayCase):
    """Messages that the branches of #144, #145, #146 and #154 sent on the simulated robot."""

    def test_a_mode_shows_its_phase_distance_and_end(self) -> None:  # F7
        item = self.decode((1.0, "tx", "A,1,2,40"), (1.1, "rx", "A,21,2,1,900,0"), (1.2, "rx", "A,22,2,2,660,670"),
                           (1.3, "rx", "A,23,2,5,2200,2200"), (1.4, "rx", "Z,1,2,6"))
        self.assertEqual([(s[2], s[3]) for s in lane(item, "Mode")],
                         [("obstacle avoidance: waiting", "neutral"), ("obstacle avoidance: driving", "good"),
                          ("obstacle avoidance: turning right", "active")])
        self.assertEqual(signal(item, "distance_cm"), [90, 66, 220])
        self.assertEqual(signal(item, "filtered_cm"), [None, 67, 220])  # 0 means not yet
        self.assertEqual([s[2] for s in lane(item, "Command")], ["obstacle avoidance at 40%"])
        self.assertEqual(item["events"], [[1.4, "result", "Obstacle avoidance ended: boxed in"]])
        self.assertEqual(item["unknown"], {})

    def test_an_old_ping_is_not_shown_as_a_distance(self) -> None:  # F8
        item = self.decode((1.0, "rx", "A,1,3,2,450,450"), (1.1, "rx", "G,0,0,0,0,3,0,0"),
                           (1.2, "rx", "A,2,3,2,450,450"))
        self.assertEqual(signal(item, "distance_cm"), [45, None, None])

    def test_the_self_check_names_the_parts(self) -> None:  # F20
        for report, kind, text in (
                ("Q,1,2,192,0,0", "fault", "failed: gyro; not tested: left track, right track."),
                ("Q,1,0,0,38,41", "result", "every part passed. Power that turned it: left track 38%")):
            [event] = self.decode((1.0, "rx", report))["events"]
            self.assertEqual(event[1], kind)
            self.assertIn(text, event[2])

    def test_a_scan_pairs_each_angle_with_its_distance(self) -> None:  # F21
        item = self.decode((1.0, "rx", "A,1,5,1,900,900,0"), (2.0, "rx", "A,2,5,2,900,900,3"),
                           (2.1, "rx", "A,3,5,2,0,900,6"), (2.1, "rx", "A,4,5,2,4000,900,9"), (2.2, "rx", "Z,1,5,9"),
                           (9.0, "rx", "A,5,5,2,300,300,1"), (9.1, "rx", "A,6,5,2,300,300"))
        self.assertEqual(signal(item, "scan_angle_deg"), [3, 6, 9, None, 1])  # not while it waits
        self.assertEqual(signal(item, "scan_distance_cm"), [90, None, 400, None, 30])  # 0 means no echo
        self.assertEqual(item["events"], [[2.2, "result", "Scan ended: scanned"]])
        self.assertEqual(sum(item["unknown"].values()), 1)  # a scan without its angle

    def test_a_scan_that_starts_again_at_once_is_a_new_one(self) -> None:  # F21
        for between in ("Z,1,5,1", "A,3,5,1,900,900,0"):  # it ended, or only the wait of the next one arrived
            item = self.decode((1.0, "rx", "A,1,5,2,900,900,10"), (1.1, "rx", "A,2,5,2,900,900,20"),
                               (1.2, "rx", between), (1.5, "rx", "A,4,5,2,500,500,0"),
                               (1.6, "rx", "A,5,5,2,500,500,10"))
            self.assertEqual(signal(item, "scan_angle_deg"), [10, 20, None, 0, 10], between)
            self.assertEqual(len(signal(item, "scan_distance_cm")), 5)

    def test_the_no_floor_fault_has_its_name(self) -> None:  # S8
        self.assertEqual(self.decode((1.0, "rx", "T,1,2,0,0,7400,8"))["events"], [[1.0, "fault", "Fault: no floor"]])

    def test_numbers_without_a_name_still_show(self) -> None:
        item = self.decode((1.0, "rx", "A,1,9,3,100,100"), (1.1, "rx", "Z,1,9,99"), (1.2, "rx", "A,1,2"))
        self.assertEqual(lane(item, "Mode")[0][2], "mode 9: phase 3")
        self.assertEqual(item["events"][0][2], "Mode 9 ended: result 99")
        self.assertEqual(sum(item["unknown"].values()), 1)

    def test_the_names_match_the_protocol_once_it_has_them(self) -> None:
        for name in ("MODE_NAMES", "MODE_RESULTS"):
            ours = getattr(modes, name)
            for number, text in getattr(protocol, name, {}).items():
                self.assertEqual(ours[number], text)
        for mode, phases in getattr(protocol, "MODE_PHASES", {}).items():
            self.assertEqual({n: modes.MODE_PHASES[mode][n] for n in phases}, phases)
        self.assertEqual(getattr(protocol, "CHECK_PARTS", modes.CHECK_PARTS), modes.CHECK_PARTS)
        if modes.FAULTS.keys() & protocol.FAULTS.keys():
            self.assertEqual({**protocol.FAULTS, **modes.FAULTS}, protocol.FAULTS)


class UntrustedTests(ReplayCase):
    def test_bad_lines_are_left_out_and_counted(self) -> None:
        path = self.record(lines((1.0, "rx", "T,1,0,0,0,7400,0"))
                           + '{"t": NaN, "dir": "rx", "msg": "V"}\n{"t": -1, "dir": "rx", "msg": "V"}\n'
                           + '{"t": true, "dir": "rx", "msg": "V"}\n[1]\n"x"\n'
                           + json.dumps({"t": 2, "dir": "rx", "msg": "T," + "9" * 5000}) + "\n"
                           + '{"t": 1.2, "dir": "rx", "ms')
        item = replay.recording(path)
        self.assertEqual((item["messages"], item["skipped"]), (1, 7))

    def test_a_message_cannot_leave_the_data_element(self) -> None:
        note = "</script><script>alert(1)</script><!-- __RECORDINGS__"
        self.record(lines((1.0, "note", note)))
        html = replay.page(replay.load(self.folder))
        data = re.search(r'<script id="data" type="application/json">(.*?)</script>', html, re.S)
        self.assertIsNotNone(data)
        self.assertEqual(json.loads(data[1])["recordings"][0]["events"][0][2], note)
        self.assertEqual(html.count("<script"), 2)

    def test_the_event_list_is_bounded_and_says_so(self) -> None:
        item = self.decode(*((i / 100, "note", "x") for i in range(replay.MAX_EVENTS + 5)))
        self.assertEqual((len(item["events"]), item["events_left_out"]), (replay.MAX_EVENTS, 5))

    def test_file_names_cannot_control_the_terminal(self) -> None:
        self.assertEqual(cli.printable("a\x1b[2Jb\n\u202ec é"), "a\\x1b[2Jb\\n\\u202ec é")
        run = {"run": "r", "recordings": [{**self.decode((1.0, "note", "x")), "name": "a\x1b[2J"}]}
        out = io.StringIO()
        with contextlib.redirect_stdout(out), mock.patch.object(replay, "load", return_value=run):
            code = cli.main(["replay", str(self.folder), "--out", str(self.folder / "p.html"), "--no-open"])
        self.assertEqual(code, 0)
        self.assertNotIn("\x1b", out.getvalue())
        self.assertIn("a\\x1b[2J", out.getvalue())

    def test_the_page_loads_nothing(self) -> None:
        self.record("")
        html = replay.page(replay.load(self.folder))
        self.assertIn("default-src 'none'", html)
        self.assertNotRegex(html, r"https?://")

    def test_a_broken_report_does_not_stop_the_replay(self) -> None:
        self.record(lines((1.0, "rx", "V,1,2,3")))
        for text in ("{", "[]", '{"reports": [1]}', '{"reports": [{"test": "drive", "results": 3}]}'):
            with self.subTest(report=text):
                (self.folder / "report.json").write_text(text, encoding="utf-8")
                self.assertEqual(replay.load(self.folder)["recordings"][0]["checks"], [])


class CommandTests(ReplayCase):
    def run_conq(self, *args: str) -> tuple[int, dict]:
        out = io.StringIO()
        with contextlib.redirect_stdout(out), mock.patch("webbrowser.open") as browser:
            code = cli.main(["replay", *args, "--json"])
        browser.assert_not_called()
        return code, json.loads(out.getvalue())

    def test_replays_a_real_run_with_its_checks_and_csv(self) -> None:
        page = self.folder / "page.html"
        code, data = self.run_conq(str(INCREMENT_2), "--out", str(page), "--csv", str(self.folder / "csv"))
        self.assertEqual(code, 0)
        self.assertTrue(page.is_file())
        logs = {p.stem for p in (INCREMENT_2 / "logs").glob("*.jsonl")}
        self.assertEqual({r["name"] for r in data["recordings"]}, logs)
        for item in data["recordings"]:  # every message of protocol 8 is understood
            self.assertEqual((item["skipped"], item["unknown"]), (0, {}), item["name"])
        with (self.folder / "csv" / "heading_hold.csv").open(encoding="utf-8", newline="") as table:
            rows = list(csv.DictReader(table))
        self.assertGreater(max(int(r["left_pwm"]) for r in rows if r["left_pwm"]), 0)
        run = replay.load(INCREMENT_2)
        self.assertTrue(all(r["checks"] and r["status"] for r in run["recordings"]))

    def test_without_a_recording_it_takes_the_latest_run(self) -> None:
        runs = self.folder / "build" / "robot-tests"
        for name in ("20270101-100000", "20270102-100000"):
            (runs / name / "logs").mkdir(parents=True)
            (runs / name / "logs" / "a.jsonl").write_text("", encoding="utf-8")
        (runs / "20270103-100000").mkdir()  # nothing recorded
        with mock.patch.object(cli, "repo_root", return_value=self.folder):
            code, data = self.run_conq()
        self.assertEqual(code, 0)
        self.assertEqual(Path(data["page"]), self.folder / "build" / "replay" / "20270102-100000.html")

    def test_says_when_there_is_nothing_to_replay(self) -> None:
        code, data = self.run_conq(str(self.folder))
        self.assertEqual(code, 2)
        self.assertIn("no recording", data["error"])


if __name__ == "__main__":
    unittest.main()
