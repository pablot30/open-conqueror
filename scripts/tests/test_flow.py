"""Tests for scripts/flow.py. No network: GitHub is faked."""

from __future__ import annotations

import sys
import unittest
from datetime import datetime, timezone
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent.parent))

import flow  # noqa: E402

NOW = datetime(2026, 12, 30, 12, tzinfo=timezone.utc)


def pull(number, opened, merged=None, robot=False, draft=False, title="a change", state=None, updated=None):
    return {"number": number, "title": title, "created_at": opened, "merged_at": merged, "draft": draft,
            "state": state or ("closed" if merged else "open"), "updated_at": updated or merged or opened,
            "labels": [{"name": "needs-robot"}] if robot else []}


def comment(body, at="2026-12-29T12:00:00Z", who="OWNER"):
    return {"body": body, "created_at": at, "author_association": who}


def github(pulls, comments=None):
    def fetch(path):
        if path.split("?")[0].endswith("/pulls"):
            return pulls
        return (comments or {}).get(int(path.split("/issues/")[1].split("/")[0]), [])
    return fetch


class FlowTests(unittest.TestCase):
    def test_robot_work_is_timed_apart_and_old_merges_are_left_out(self) -> None:
        pulls = [pull(1, "2026-12-19T12:00:00Z", "2026-12-29T13:00:00Z", robot=True),
                 pull(2, "2026-12-29T12:00:00Z", "2026-12-29T14:00:00Z"),
                 pull(3, "2026-12-29T12:00:00Z", "2026-12-29T16:00:00Z"),
                 pull(4, "2026-12-01T12:00:00Z", "2026-12-20T12:00:00Z")]
        result = flow.collect(7, github(pulls, {1: [comment("**Robot check, 2026-12-29: passed.** Fine")]}), NOW)
        self.assertEqual(result["merged"]["robot"], {"count": 1, "median_h": 241.0, "longest_h": 241.0})
        self.assertEqual(result["merged"]["other"], {"count": 2, "median_h": 3.0, "longest_h": 4.0})
        self.assertEqual(result["robot_opened_to_passed"]["median_h"], 240.0)

    def test_a_result_written_down_after_the_merge_counts_as_the_merge(self) -> None:
        pulls = [pull(1, "2026-12-28T12:00:00Z", "2026-12-28T14:00:00Z", robot=True)]
        result = flow.collect(7, github(pulls, {1: [comment("Robot check, 2026-12-28: passed.")]}), NOW)
        self.assertEqual(result["robot_opened_to_passed"]["median_h"], 2.0)

    def test_a_failed_check_still_waits_until_a_later_one_passes(self) -> None:
        failed = comment("Robot check, 2026-12-28: failed. It drifts", "2026-12-28T12:00:00Z")
        pulls = [pull(1, "2026-12-27T12:00:00Z", robot=True, draft=True),
                 pull(2, "2026-12-26T12:00:00Z", robot=True, draft=True)]
        result = flow.collect(7, github(pulls, {1: [failed], 2: [comment("Robot check, 2026-12-29: passed."), failed]}), NOW)
        self.assertEqual([e["number"] for e in result["waiting_for_robot"]], [1])
        self.assertEqual([e["number"] for e in result["passed_not_merged"]], [2])
        self.assertEqual((result["robot_checked"], result["robot_failed"]), ([1, 2], [1, 2]))

    def test_recent_checks_count_on_abandoned_and_earlier_merged_work(self) -> None:
        failed = comment("Robot check, 2026-12-29: failed.")
        recent = "2026-12-29T12:00:00Z"
        pulls = [pull(1, "2026-12-10T12:00:00Z", robot=True, state="closed", updated=recent),
                 pull(2, "2026-12-10T12:00:00Z", "2026-12-11T12:00:00Z", robot=True, updated=recent)]
        result = flow.collect(7, github(pulls, {1: [failed], 2: [failed]}), NOW)
        self.assertEqual((result["robot_checked"], result["robot_failed"]), ([1, 2], [1, 2]))
        self.assertEqual((result["merged"]["robot"]["count"], result["waiting_for_robot"]), (0, []))
        self.assertEqual(result["merged_without_recorded_check"], [])

    def test_only_results_from_the_repos_own_people_count(self) -> None:
        for body, who in (("Robot check, 2026-12-29: passed.", "NONE"),
                          ("Robot-check brief: high confidence, the tests passed", "OWNER"),
                          ("The robot check passed, I think", "OWNER")):
            self.assertEqual(flow.results([comment(body, who=who)]), [], body)
        every = comment("**Robot check, 2026-12-29: every robot check passed.** One fix")
        self.assertEqual([passed for _, passed in flow.results([every])], [True])

    def test_gaps_in_the_records_are_shown(self) -> None:
        pulls = [pull(1, "2026-12-29T12:00:00Z", "2026-12-29T13:00:00Z", robot=True),
                 pull(2, "2026-12-29T12:00:00Z", draft=True), pull(3, "2026-12-29T12:00:00Z")]
        result = flow.collect(7, github(pulls), NOW)
        self.assertEqual(result["merged_without_recorded_check"], [1])
        text = flow.as_text(result)
        self.assertIn("Merged without a recorded robot check: #1", text)
        self.assertIn("check why they're open: #2", text)

    def test_waiting_ones_come_oldest_first_and_cannot_drive_the_terminal(self) -> None:
        pulls = [pull(1, "2026-12-30T11:30:00Z", robot=True, draft=True, title="evil\x1b[2J"),
                 pull(2, "2026-12-20T12:00:00Z", robot=True, draft=True)]
        text = flow.as_text(flow.collect(7, github(pulls), NOW))
        self.assertNotIn("\x1b", text)
        self.assertIn("## Waiting for the robot: 2\n- #2 a change (open 10 days)\n- #1 evil\\x1b[2J (open 30 min)", text)

    def test_unknown_is_an_error_and_not_a_zero(self) -> None:
        self.assertFalse(flow.collect(7, lambda path: None, NOW)["ok"])
        pulls = [pull(1, "2026-12-29T12:00:00Z", robot=True, draft=True)]
        broken = flow.collect(7, lambda path: pulls if "/pulls" in path else None, NOW)
        self.assertFalse(broken["ok"])
        self.assertIn("#1", flow.as_text(broken))


if __name__ == "__main__":
    unittest.main()
