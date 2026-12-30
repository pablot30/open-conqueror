"""D8: the computer records logs. `conq test` copies every run to the folder
named in conq.local.ini or by CONQ_ARCHIVE, so runs are kept outside the repo
(#111)."""

import io
import json
import os
import tempfile
import unittest
from pathlib import Path
from unittest import mock

from conq import cli, robottest

ROOT = Path(__file__).resolve().parents[2]


def make_run(folder: Path, name: str = "20261217-213000") -> Path:
    run_dir = folder / "runs" / name
    (run_dir / "logs").mkdir(parents=True)
    (run_dir / "report.json").write_text('{"ok": true}', encoding="utf-8")
    (run_dir / "logs" / "health.jsonl").write_text('{"t": 1}\n', encoding="utf-8")
    (run_dir / "logs" / "stops.jsonl").write_text('{"t": 2}\n', encoding="utf-8")
    return run_dir


def files(folder: Path) -> dict[str, str]:
    return {p.relative_to(folder).as_posix(): p.read_text(encoding="utf-8")
            for p in folder.rglob("*") if p.is_file()}


class ArchiveRunTests(unittest.TestCase):
    """D8: robottest.archive_run, the pure part."""

    def setUp(self) -> None:
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.folder = Path(temp.name)
        self.run_dir = make_run(self.folder)
        self.archive = self.folder / "archive"

    def test_copies_every_file(self) -> None:
        target = robottest.archive_run(self.run_dir, str(self.archive))
        self.assertEqual(target, self.archive / self.run_dir.name)
        self.assertEqual(files(target), files(self.run_dir))
        self.assertEqual(len(files(target)), 3)

    def test_creates_the_archive_folder(self) -> None:
        archive = self.archive / "deeper" / "still"
        target = robottest.archive_run(self.run_dir, str(archive))
        self.assertTrue((target / "report.json").is_file())

    def test_never_overwrites(self) -> None:
        taken = self.archive / self.run_dir.name
        taken.mkdir(parents=True)
        (taken / "report.json").write_text("older run", encoding="utf-8")
        (self.archive / f"{self.run_dir.name}-2").mkdir()

        target = robottest.archive_run(self.run_dir, str(self.archive))

        self.assertEqual(target, self.archive / f"{self.run_dir.name}-3")
        self.assertEqual((taken / "report.json").read_text(encoding="utf-8"), "older run")
        self.assertEqual(files(self.archive / f"{self.run_dir.name}-2"), {})
        self.assertEqual(files(target), files(self.run_dir))

    def test_unset_archive_copies_nothing(self) -> None:
        self.assertIsNone(robottest.archive_run(self.run_dir, None))
        self.assertIsNone(robottest.archive_run(self.run_dir, ""))
        self.assertFalse(self.archive.exists())

    def test_a_failed_copy_raises_and_keeps_the_run(self) -> None:
        blocker = self.folder / "a-file"
        blocker.write_text("not a folder", encoding="utf-8")
        with self.assertRaises(OSError):
            robottest.archive_run(self.run_dir, str(blocker))
        self.assertEqual(len(files(self.run_dir)), 3)

    def test_an_archive_inside_the_run_is_refused(self) -> None:
        before = files(self.run_dir)
        for archive in (self.run_dir, self.run_dir / "archive", self.run_dir / "logs" / "deeper",
                        self.run_dir / "logs" / ".."):
            with self.subTest(archive=archive.relative_to(self.folder).as_posix()):
                with self.assertRaisesRegex(OSError, "inside the run folder"):
                    robottest.archive_run(self.run_dir, str(archive))
                self.assertEqual(files(self.run_dir), before)
                self.assertFalse((self.run_dir / "archive").exists())
                self.assertFalse((self.run_dir / "logs" / "deeper").exists())

    def test_an_archive_beside_the_runs_is_allowed(self) -> None:
        target = robottest.archive_run(self.run_dir, str(self.run_dir.parent))
        self.assertEqual(target, self.run_dir.parent / f"{self.run_dir.name}-2")
        self.assertEqual(files(target), files(self.run_dir))


class CliArchiveTests(unittest.TestCase):
    """D8: what `conq test` does with CONQ_ARCHIVE and conq.local.ini."""

    def setUp(self) -> None:
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.folder = Path(temp.name)
        self.run_dir = make_run(self.folder)
        # Never this computer's own settings: these tests mustn't write into a real archive.
        self.config = self.folder / "conq.local.ini"
        patch = mock.patch.object(cli, "local_config", return_value=self.config)
        patch.start()
        self.addCleanup(patch.stop)

    def archive_with(self, value: str | None) -> tuple[Path | None, str]:
        env = {k: v for k, v in os.environ.items() if k != "CONQ_ARCHIVE"}
        if value is not None:
            env["CONQ_ARCHIVE"] = value
        with mock.patch.dict(os.environ, env, clear=True), \
                mock.patch("sys.stderr", new_callable=io.StringIO) as stderr:
            target = cli.archive_run(self.run_dir)
        return target, stderr.getvalue()

    def test_unset_variable_only_prints_its_hint(self) -> None:
        for value in (None, "", "  "):
            with self.subTest(value=value):
                before = files(self.folder)
                target, err = self.archive_with(value)
                self.assertIsNone(target)
                self.assertIn("CONQ_ARCHIVE", err)
                self.assertEqual(len(err.strip().splitlines()), 1)
                self.assertEqual(files(self.folder), before)

    def test_set_variable_copies_quietly(self) -> None:
        target, err = self.archive_with(str(self.folder / "archive"))
        self.assertEqual(target, self.folder / "archive" / self.run_dir.name)
        self.assertEqual(err, "")

    def test_the_settings_file_names_the_folder(self) -> None:
        full = self.folder / "full 100%"
        for value in (str(full), "beside/archive"):
            for encoding in ("utf-8", "utf-8-sig"):  # Windows Notepad may add a byte order mark
                with self.subTest(value=value, encoding=encoding):
                    self.config.write_text(f"[conq]\narchive = {value}\n", encoding=encoding)
                    target, err = self.archive_with(None)
                    self.assertEqual(err, "")
                    self.assertEqual(target.parent, self.folder / value)
                    self.assertEqual(files(target), files(self.run_dir))

    def test_the_variable_wins_over_the_settings_file(self) -> None:
        self.config.write_text("[conq]\narchive = from-file\n", encoding="utf-8")
        target, _ = self.archive_with(str(self.folder / "from-variable"))
        self.assertEqual(target.parent, self.folder / "from-variable")
        self.assertFalse((self.folder / "from-file").exists())

    def test_a_settings_file_without_an_archive_only_prints_the_hint(self) -> None:
        for text in ("", "[conq]\n", "[conq]\narchive =\n", "[other]\narchive = x\n"):
            with self.subTest(text=text):
                self.config.write_text(text, encoding="utf-8")
                target, err = self.archive_with(None)
                self.assertIsNone(target)
                self.assertIn("conq.local.ini", err)

    def test_a_broken_settings_file_only_warns(self) -> None:
        for content in (b"archive = x\n", b"[conq]\narchive = \xff\n"):
            with self.subTest(content=content):
                self.config.write_bytes(content)
                target, err = self.archive_with(None)
                self.assertIsNone(target)
                self.assertIn("Warning: could not read conq.local.ini", err)

    def test_git_ignores_the_settings_file(self) -> None:
        self.assertIn("conq.local.ini", (ROOT / ".gitignore").read_text(encoding="utf-8").splitlines())

    def test_a_failed_copy_only_warns(self) -> None:
        with mock.patch.object(robottest.shutil, "copytree", side_effect=PermissionError("denied")):
            target, err = self.archive_with(str(self.folder / "archive"))
        self.assertIsNone(target)
        self.assertIn("Warning", err)
        self.assertIn("denied", err)
        self.assertEqual(len(files(self.run_dir)), 3)

    def test_an_archive_inside_the_run_only_warns(self) -> None:
        target, err = self.archive_with(str(self.run_dir / "archive"))
        self.assertIsNone(target)
        self.assertIn("Warning", err)
        self.assertEqual(len(files(self.run_dir)), 3)

    def run_conq_test(self, archive: Path, log_dir: Path, run_test) -> tuple[int, str]:
        test_file = ROOT / "tests" / "robot" / "health.py"
        with mock.patch.dict(os.environ, {"CONQ_ARCHIVE": str(archive)}), \
                mock.patch.object(robottest, "run_test", run_test), \
                mock.patch("sys.stdin.isatty", return_value=False), \
                mock.patch("sys.stderr", new_callable=io.StringIO), \
                mock.patch("sys.stdout", new_callable=io.StringIO) as stdout:
            code = cli.main(["test", str(test_file), "--port", "x", "--log-dir", str(log_dir), "--json"])
        return code, stdout.getvalue()

    def test_a_failed_run_is_archived_and_named_in_the_json(self) -> None:
        def failed(test, port, log_path, answers, interactive):
            log_path.write_text('{"t": 1}\n', encoding="utf-8")
            return {"test": test.name, "status": "failed", "results": []}

        archive, log_dir = self.folder / "archive", self.folder / "run-a"
        code, out = self.run_conq_test(archive, log_dir, failed)

        self.assertEqual(code, 1)  # the run's own exit code is kept
        data = json.loads(out)
        self.assertEqual(data["archive"], (archive / "run-a").as_posix())
        self.assertEqual(files(archive / "run-a"), files(log_dir))
        self.assertIn("report.json", files(archive / "run-a"))
        self.assertIn("logs/health.jsonl", files(archive / "run-a"))

    def test_a_stopped_run_is_archived(self) -> None:
        def stopped(test, port, log_path, answers, interactive):
            log_path.write_text('{"t": 1}\n', encoding="utf-8")
            raise KeyboardInterrupt

        archive, log_dir = self.folder / "archive", self.folder / "run-b"
        with self.assertRaises(KeyboardInterrupt):
            self.run_conq_test(archive, log_dir, stopped)
        self.assertEqual(files(archive / "run-b"), {"logs/health.jsonl": '{"t": 1}\n'})


if __name__ == "__main__":
    unittest.main()
