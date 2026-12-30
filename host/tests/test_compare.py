"""Comparing two runs on one page: what is paired with what, and where they
line up. Covers D9. On published recordings: no robot needed."""

import contextlib
import io
import json
import tempfile
import unittest
from pathlib import Path

from conq import cli, replay

REPORTS = Path(__file__).resolve().parents[2] / "docs" / "test-reports"
FIRST, SECOND = REPORTS / "2026-11-12-increment-1", REPORTS / "2026-11-20-increment-2"


class CompareTests(unittest.TestCase):
    def setUp(self) -> None:
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.folder = Path(temp.name)

    def log(self, name: str, *rows: tuple[float, str, str]) -> Path:
        path = self.folder / name
        path.write_text("".join(json.dumps({"t": t, "dir": d, "msg": m}) + "\n" for t, d, m in rows))
        return path

    def run_conq(self, *args: str) -> tuple[int, dict]:
        out = io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(io.StringIO()):
            code = cli.main(["replay", *args, "--json"])
        return code, json.loads(out.getvalue())

    def test_runs_are_paired_by_test_name(self) -> None:
        a, b = replay.load(FIRST), replay.load(SECOND)
        run = replay.compare(a, b)
        self.assertEqual([r["name"] for r in run["recordings"]],
                         ["directions", "mode_button", "stops", "version_and_standby"])
        self.assertEqual(run["only"][0], [])
        self.assertIn("heading_hold", run["only"][1])
        for item in run["recordings"]:
            ours = next(r for r in a["recordings"] if r["name"] == item["name"])
            theirs = next(r for r in b["recordings"] if r["name"] == item["name"])
            got = {s["key"]: (s["t"], s["v"], s["other"]) for c in item["charts"] for s in c["signals"]}
            signals = [{s["key"]: s for c in r["charts"] for s in c["signals"]} for r in (ours, theirs)]
            self.assertEqual(got.keys(), signals[0].keys() | signals[1].keys())
            for key, (t, v, other) in got.items():
                self.assertEqual(t, signals[0].get(key, {"t": []})["t"])
                self.assertEqual(other["v"], signals[1].get(key, {"v": []})["v"])  # protocol 1 had fewer signals

    def test_they_line_up_at_the_first_step_they_share(self) -> None:
        a = self.log("a.jsonl", (1, "note", "only in a"), (2, "note", "go"), (5, "note", "go"), (6, "tx", "D,30,30"))
        b = self.log("b.jsonl", (1, "tx", "D,0,0"), (3, "tx", "D,30,30"), (4, "note", "go"), (9, "note", "go"))
        run = replay.compare(replay.load(a), replay.load(b))  # two files, with different names
        self.assertEqual(run["recordings"][0]["moments"],
                         [["go", 2, 4], ["go (2)", 5, 9], ["the first drive command", 6, 3],
                          ["the start of the recording", 0, 0]])

    def test_checks_stand_side_by_side(self) -> None:
        def run(name: str, *checks: list[str]) -> dict:
            item = replay.recording(self.log(name, (1, "note", "x")))
            return {"run": name, "recordings": [{**item, "checks": list(checks)}]}
        both = replay.compare(run("a", ["one", "passed", "1"], ["same", "passed", "2"], ["same", "failed", "3"]),
                              run("b", ["same", "failed", "4"], ["same", "passed", "5"], ["new", "passed", "6"]))
        self.assertEqual(both["recordings"][0]["checks"], [
            ["one", "passed", "1", "", ""], ["same", "passed", "2", "failed", "4"],
            ["same", "failed", "3", "passed", "5"], ["new", "", "", "passed", "6"]])

    def test_the_command_writes_one_page(self) -> None:
        page = self.folder / "page.html"
        code, data = self.run_conq(str(FIRST), str(SECOND), "--out", str(page))
        self.assertEqual((code, len(data["recordings"]), data["compared_with"]), (0, 4, SECOND.name))
        self.assertIn("connect-src 'none'", page.read_text(encoding="utf-8"))

    def test_it_says_why_it_cannot_compare(self) -> None:
        run = self.folder / "run"
        (run / "logs").mkdir(parents=True)
        for name in ("x", "y"):
            self.log(f"run/logs/{name}.jsonl", (1, "note", "x"))
        code, data = self.run_conq(str(run), str(FIRST))
        self.assertEqual(code, 2)
        self.assertIn("no test in common", data["error"])
        self.assertEqual(self.run_conq(str(FIRST), str(SECOND), "--csv", str(self.folder))[0], 2)


if __name__ == "__main__":
    unittest.main()
