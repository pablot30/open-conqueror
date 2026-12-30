"""How changes flow from opening to merging, and what waits for the robot.
Used by `python scripts/dev.py flow` for the steward's weekly page: is the
time with the robot still the bottleneck?

It reads GitHub through `gh api` and changes nothing. Two conventions feed it:
- a pull request that needs a robot check has the label `needs-robot`;
- each result is a comment that starts "Robot check, YYYY-MM-DD: passed" (or
  "failed"), written by someone with access to the repo.
Pull requests opened before 2026-12-17 don't have the label, so a window that
reaches further back counts their robot work under "everything else".
"""

from __future__ import annotations

import re
from datetime import datetime, timedelta, timezone
from statistics import median
from typing import Any

from status import REPO, Fetch, gh_fetch, safe

LABEL = "needs-robot"
TRUSTED = ("OWNER", "MEMBER", "COLLABORATOR")  # the repo is public: anyone can comment
RESULT = re.compile(r"\W*Robot check\b(?! brief|-)[^\n]*?\b(passed|failed)\b", re.IGNORECASE)


def when(text: str) -> datetime:
    return datetime.fromisoformat(text.replace("Z", "+00:00"))


def hours(start: datetime, end: datetime) -> float:
    return round((end - start).total_seconds() / 3600, 1)


def results(comments: list[dict[str, Any]]) -> list[tuple[datetime, bool]]:
    """(when, passed) for each robot check result, oldest first."""
    found = []
    for comment in comments:
        match = RESULT.match(comment.get("body") or "")
        if match and comment.get("author_association") in TRUSTED:
            found.append((when(comment["created_at"]), match.group(1).lower() == "passed"))
    return sorted(found)


def times(values: list[float]) -> dict[str, Any]:
    return {"count": len(values), "median_h": round(median(values), 1) if values else None,
            "longest_h": max(values, default=None)}


def collect(days: int = 7, fetch: Fetch = gh_fetch, now: datetime | None = None) -> dict[str, Any]:
    now = now or datetime.now(timezone.utc)
    since = now - timedelta(days=days)
    result: dict[str, Any] = {"ok": False, "days": days}
    pulls = fetch(f"repos/{REPO}/pulls?state=all&per_page=100")
    if pulls is None:
        return {**result, "error": "GitHub not reachable (no `gh`, not logged in, or offline)"}
    merged: dict[str, list[float]] = {"robot": [], "other": []}
    before_check: list[float] = []
    waiting, passed_open, unlabelled, unrecorded, checked, failed = [], [], [], [], [], []
    for pr in pulls:
        robot = any(label["name"] == LABEL for label in pr.get("labels", []))
        opened, number = when(pr["created_at"]), pr["number"]
        merged_at = when(pr["merged_at"]) if pr.get("merged_at") else None
        is_open = pr["state"] == "open"
        in_window = merged_at is not None and merged_at >= since
        if in_window:
            merged["robot" if robot else "other"].append(hours(opened, merged_at))
        entry = {"number": number, "title": pr["title"], "open_h": hours(opened, now)}
        if not robot:
            if is_open and pr.get("draft"):
                unlabelled.append(entry)
            continue
        # A new comment updates its pull request, so an older one holds no recent result.
        if not (is_open or in_window or when(pr["updated_at"]) >= since):
            continue
        comments = fetch(f"repos/{REPO}/issues/{number}/comments?per_page=100")
        if comments is None:
            return {**result, "error": f"GitHub didn't return the comments of #{number}"}
        checks = results(comments)
        recent = [passed for at, passed in checks if at >= since]
        if recent:
            checked.append(number)
            if not all(recent):
                failed.append(number)
        first_pass = next((at for at, passed in checks if passed), None)
        if is_open:
            (passed_open if checks and checks[-1][1] else waiting).append(entry)
        elif not in_window:
            continue  # closed without merging, or merged earlier: only its recent checks count
        elif first_pass is None:
            unrecorded.append(number)
        else:
            before_check.append(hours(opened, min(first_pass, merged_at)))  # a result can be written down late
    return {**result, "ok": True,
            "merged": {kind: times(values) for kind, values in merged.items()},
            "robot_opened_to_passed": times(before_check),
            "waiting_for_robot": sorted(waiting, key=lambda e: -e["open_h"]),
            "passed_not_merged": passed_open,
            "robot_checked": sorted(checked), "robot_failed": sorted(failed),
            "merged_without_recorded_check": sorted(unrecorded),
            "drafts_without_label": unlabelled}


def span(value: float | None) -> str:
    if value is None:
        return "-"
    return f"{value * 60:.0f} min" if value < 1 else f"{value:.0f} h" if value < 48 else f"{value / 24:.0f} days"


def numbers(items: list[Any]) -> str:
    return ", ".join(f"#{item['number'] if isinstance(item, dict) else item}" for item in items)


def as_text(flow: dict[str, Any]) -> str:
    if not flow["ok"]:
        return flow["error"]
    lines = [f"# Flow of changes, last {flow['days']} days"]
    for kind, name in (("robot", "Robot work"), ("other", "Everything else")):
        t = flow["merged"][kind]
        lines.append(f"- {name}: {t['count']} merged" + (
            f", median {span(t['median_h'])} from opening to merging, longest {span(t['longest_h'])}" if t["count"] else ""))
    t = flow["robot_opened_to_passed"]
    if t["count"]:
        lines.append(f"- Robot work merged: median {span(t['median_h'])} from opening to its first passed robot check")
    lines.append(f"- Robot checks: {len(flow['robot_checked'])} pull requests checked, "
                 f"{len(flow['robot_failed'])} failed at least once"
                 + (f" ({numbers(flow['robot_failed'])})" if flow["robot_failed"] else ""))
    waiting = flow["waiting_for_robot"]
    lines.append(f"## Waiting for the robot: {len(waiting)}")
    lines += [f"- #{e['number']} {safe(e['title'])} (open {span(e['open_h'])})" for e in waiting]
    for key, heading in (("passed_not_merged", "Robot check passed, not merged yet"),
                         ("merged_without_recorded_check", "Merged without a recorded robot check"),
                         ("drafts_without_label", f"Drafts without the label {LABEL}: check why they're open")):
        if flow[key]:
            lines.append(f"## {heading}: {numbers(flow[key])}")
    return "\n".join(lines)
