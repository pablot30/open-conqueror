"""The project's status at a glance, for the brief that starts each session
(decision 0015). Used by `python scripts/dev.py status` and by the Claude Code
SessionStart hook in .claude/settings.json.

It reads GitHub through `gh api` (the REST API, which also works in cloud
sessions) and the repo's own test reports. It changes nothing. Without `gh`,
or offline, it says so and still reports what the repo knows.
"""

from __future__ import annotations

import json
import shutil
import subprocess
from datetime import date
from pathlib import Path
from typing import Any, Callable

REPO = "pablot30/open-conqueror"
CODEX = "chatgpt-codex-connector[bot]"
LABELS = ("decision", "ready", "research")

Fetch = Callable[[str], Any]


def gh_fetch(path: str) -> Any:
    """One REST call through gh, or None if gh is missing or the call fails."""
    gh = shutil.which("gh")
    if gh is None:
        return None
    proc = subprocess.run([gh, "api", "--paginate", "--slurp", path], text=True,
                          capture_output=True, check=False, timeout=30)
    if proc.returncode != 0:
        return None
    pages = json.loads(proc.stdout or "[]")
    if pages and all(isinstance(page, list) for page in pages):
        return [item for page in pages for item in page]
    return pages


def unanswered(comments: list[dict[str, Any]]) -> int:
    """Codex review comments that no later comment replies to."""
    answered = {c.get("in_reply_to_id") for c in comments if c.get("in_reply_to_id")}
    return sum(1 for c in comments
               if c.get("user", {}).get("login") == CODEX and not c.get("in_reply_to_id")
               and c.get("id") not in answered)


def claimed(comments: list[dict[str, Any]]) -> bool:
    """A builder has taken the issue: one of its comments starts with "Builder:"."""
    return any((c.get("body") or "").startswith("Builder:") for c in comments)


def last_robot_report(root: Path) -> str | None:
    """The date of the newest test report, from its folder name (YYYY-MM-DD-...)."""
    folders = sorted(p.parent.name for p in (root / "docs" / "test-reports").glob("*/report.json"))
    return folders[-1][:10] if folders else None


def collect(root: Path, fetch: Fetch = gh_fetch, today: date | None = None) -> dict[str, Any]:
    today = today or date.today()
    report = last_robot_report(root)
    result: dict[str, Any] = {
        "ok": True, "github": True, "pull_requests": [], "issues": {label: [] for label in LABELS},
        "last_robot_report": report,
        "days_since_robot_report": (today - date.fromisoformat(report)).days if report else None,
    }
    pulls = fetch(f"repos/{REPO}/pulls?state=open&per_page=100")
    issues = fetch(f"repos/{REPO}/issues?state=open&per_page=100")
    if pulls is None or issues is None:
        result["github"] = False
        return result
    for pr in pulls:
        comments = fetch(f"repos/{REPO}/pulls/{pr['number']}/comments?per_page=100") or []
        result["pull_requests"].append({
            "number": pr["number"], "title": pr["title"], "draft": bool(pr.get("draft")),
            "author": pr.get("user", {}).get("login"), "codex_unanswered": unanswered(comments)})
    for issue in issues:
        if "pull_request" in issue:
            continue
        names = {label["name"] for label in issue.get("labels", [])}
        for label in LABELS:
            if label in names:
                entry = {"number": issue["number"], "title": issue["title"]}
                if label == "ready":
                    entry["builder"] = claimed(fetch(f"repos/{REPO}/issues/{issue['number']}/comments?per_page=100") or [])
                result["issues"][label].append(entry)
    return result


def as_text(status: dict[str, Any]) -> str:
    lines = ["# open-conqueror status"]
    if not status["github"]:
        lines.append("GitHub not reachable (no `gh`, not logged in, or offline): only the repo's facts below.")
    else:
        lines.append("## Open pull requests")
        for pr in status["pull_requests"] or []:
            notes = ["draft, waits for its robot check" if pr["draft"] else "ready to merge after review"]
            if pr["codex_unanswered"]:
                notes.append(f"{pr['codex_unanswered']} Codex comment(s) unanswered")
            lines.append(f"- #{pr['number']} {pr['title']} ({'; '.join(notes)})")
        if not status["pull_requests"]:
            lines.append("- none")
        for label, heading in (("decision", "Decisions waiting for the maintainer"),
                               ("ready", "Ready issues"), ("research", "Research requests")):
            lines.append(f"## {heading}")
            for issue in status["issues"][label]:
                extra = ""
                if label == "ready":
                    extra = " (a builder is on it)" if issue.get("builder") else " (no builder yet)"
                lines.append(f"- #{issue['number']} {issue['title']}{extra}")
            if not status["issues"][label]:
                lines.append("- none")
    report = status["last_robot_report"]
    lines.append("## Robot")
    lines.append(f"- last test report: {report}, {status['days_since_robot_report']} days ago" if report
                 else "- no test report yet")
    return "\n".join(lines)
