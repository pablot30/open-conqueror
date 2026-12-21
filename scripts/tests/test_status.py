"""Tests for scripts/status.py, the session brief's facts. No network: GitHub is faked."""

from __future__ import annotations

import argparse
import io
import sys
import tempfile
import unittest
from unittest import mock
from datetime import date
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))

import dev  # noqa: E402
import status  # noqa: E402

CODEX = status.CODEX


def fake_github(responses: dict[str, object]):
    def fetch(path: str):
        return responses.get(path.split("?")[0])
    return fetch


class StatusTests(unittest.TestCase):
    def repo(self, reports=("2026-11-12-increment-1", "2026-11-20-increment-2")) -> Path:
        root = Path(tempfile.mkdtemp())
        self.addCleanup(lambda: __import__("shutil").rmtree(root))
        for name in reports:
            (root / "docs" / "test-reports" / name).mkdir(parents=True)
            (root / "docs" / "test-reports" / name / "report.json").write_text("{}", encoding="utf-8")
        return root

    def test_codex_comments_count_until_answered(self) -> None:
        comments = [{"id": 1, "user": {"login": CODEX}}, {"id": 2, "user": {"login": CODEX}},
                    {"id": 3, "user": {"login": "someone"}, "in_reply_to_id": 1},
                    {"id": 4, "user": {"login": "someone"}}]
        self.assertEqual(status.unanswered(comments), 1)

    def test_a_builder_comment_claims_an_issue(self) -> None:
        self.assertTrue(status.claimed([{"body": "Builder: started 2026-12-17"}]))
        self.assertFalse(status.claimed([{"body": "A builder could take this"}, {"body": None}]))

    def test_last_robot_report_and_its_age(self) -> None:
        result = status.collect(self.repo(), fake_github({}), today=date(2026, 12, 17))
        self.assertEqual(result["last_robot_report"], "2026-11-20")
        self.assertEqual(result["days_since_robot_report"], 27)

    def test_without_github_the_repo_facts_remain(self) -> None:
        result = status.collect(self.repo(), lambda path: None, today=date(2026, 12, 17))
        self.assertFalse(result["github"])
        self.assertTrue(result["ok"])
        self.assertIn("GitHub not reachable", status.as_text(result))
        self.assertIn("2026-11-20, 27 days ago", status.as_text(result))

    def test_pull_requests_and_labelled_issues(self) -> None:
        repo = "repos/" + status.REPO
        github = fake_github({
            f"{repo}/pulls": [{"number": 97, "title": "F19", "draft": True, "user": {"login": "a"}}],
            f"{repo}/pulls/97/comments": [{"id": 1, "user": {"login": CODEX}}],
            f"{repo}/issues": [
                {"number": 96, "title": "moves", "labels": [{"name": "ready"}]},
                {"number": 23, "title": "camera", "labels": [{"name": "ready"}]},
                {"number": 104, "title": "code", "labels": [{"name": "research"}]},
                {"number": 97, "title": "F19", "labels": [], "pull_request": {}}],
            f"{repo}/issues/96/comments": [{"body": "Builder: started"}],
            f"{repo}/issues/23/comments": []})
        result = status.collect(self.repo(()), github, today=date(2026, 12, 17))
        self.assertEqual(result["pull_requests"], [{"number": 97, "title": "F19", "draft": True,
                                                     "author": "a", "codex_unanswered": 1}])
        self.assertEqual(result["issues"]["ready"], [{"number": 96, "title": "moves", "builder": True},
                                                     {"number": 23, "title": "camera", "builder": False}])
        self.assertEqual(result["issues"]["research"], [{"number": 104, "title": "code"}])
        self.assertEqual(result["issues"]["decision"], [])
        text = status.as_text(result)
        self.assertIn("#97 F19 (draft, waits for its robot check; 1 Codex comment(s) unanswered)", text)
        self.assertIn("#23 camera (no builder yet)", text)
        self.assertIn("no test report yet", text)

    def test_titles_cannot_drive_the_terminal(self) -> None:
        repo = "repos/" + status.REPO
        github = fake_github({
            f"{repo}/pulls": [{"number": 1, "title": "evil\x1b[2J\x07pr", "user": {"login": "a"}}],
            f"{repo}/pulls/1/comments": [],
            f"{repo}/issues": [{"number": 2, "title": "bad\x1b]0;x\x07\nissue", "labels": [{"name": "ready"}]}],
            f"{repo}/issues/2/comments": []})
        text = status.as_text(status.collect(self.repo(()), github, today=date(2026, 12, 17)))
        self.assertNotIn("\x1b", text)
        self.assertNotIn("\x07", text)
        self.assertIn("#1 evil\\x1b[2J\\x07pr", text)
        self.assertIn("#2 bad\\x1b]0;x\\x07\\nissue", text)

    def test_failed_comment_requests_stay_unknown(self) -> None:
        repo = "repos/" + status.REPO
        github = fake_github({
            f"{repo}/pulls": [{"number": 97, "title": "F19", "draft": True, "user": {"login": "a"}}],
            f"{repo}/issues": [{"number": 96, "title": "moves", "labels": [{"name": "ready"}]}]})
        result = status.collect(self.repo(()), github, today=date(2026, 12, 17))
        self.assertIsNone(result["pull_requests"][0]["codex_unanswered"])
        self.assertIsNone(result["issues"]["ready"][0]["builder"])
        text = status.as_text(result)
        self.assertIn("Codex comments unknown", text)
        self.assertIn("#96 moves (builder unknown", text)
        self.assertNotIn("no builder yet", text)

    def test_a_slow_github_counts_as_unreachable(self) -> None:
        def timeout(*args, **kwargs):
            raise status.subprocess.TimeoutExpired(cmd="gh", timeout=30)
        with mock.patch.object(status.shutil, "which", return_value="gh"), \
                mock.patch.object(status.subprocess, "run", timeout):
            self.assertIsNone(status.gh_fetch("repos/x/pulls"))
            result = status.collect(self.repo(), today=date(2026, 12, 17))
        self.assertFalse(result["github"])
        self.assertIn("2026-11-20, 27 days ago", status.as_text(result))

    def test_github_output_is_read_as_utf8_whatever_the_locale(self) -> None:
        body = '[[{"number": 7, "title": "caf\u00e9 \u201dquoted\u201d"}]]'.encode("utf-8")

        def run(*args, **kwargs):
            # Without an explicit encoding, Windows decodes with the locale's code page.
            encoding = kwargs.get("encoding") or "cp1252"
            text = body.decode(encoding, kwargs.get("errors") or "strict")
            return status.subprocess.CompletedProcess(args[0], 0, stdout=text, stderr="")
        with mock.patch.object(status.shutil, "which", return_value="gh"), \
                mock.patch.object(status.subprocess, "run", run):
            pages = status.gh_fetch("repos/x/pulls")
        self.assertEqual(pages, [{"number": 7, "title": "caf\u00e9 \u201dquoted\u201d"}])

    def test_an_emoji_title_prints_on_a_windows_code_page(self) -> None:
        result = status.collect(self.repo(), lambda path: None, today=date(2026, 12, 17))
        result.update(github=True, pull_requests=[
            {"number": 7, "title": "Robot \U0001f916 caf\u00e9", "draft": False, "author": "a", "codex_unanswered": 0}])
        captured = io.BytesIO()
        stdout = io.TextIOWrapper(captured, encoding="cp1252")
        with mock.patch.object(dev.project_status, "collect", return_value=result), \
                mock.patch.object(sys, "stdout", stdout):
            code = dev.status(argparse.Namespace(json=False))
            stdout.flush()
        self.assertEqual(code, 0)
        text = captured.getvalue().decode("cp1252")
        self.assertIn("#7 Robot \\U0001f916 caf\u00e9", text)
        self.assertIn("2026-11-20, 27 days ago", text)


if __name__ == "__main__":
    unittest.main()
