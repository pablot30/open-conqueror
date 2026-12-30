"""Checks that the changelogs keep up with the code (decision 0012).

Used by `python scripts/dev.py units`. Each UNO unit has a CHANGELOG.md with an
entry for every version. `conq` and every other firmware have one changelog for
the whole component, which changes whenever its code does.
"""

from __future__ import annotations

import re
from pathlib import Path
from typing import Any

# False: a missing entry is a warning. Issue #161 turns this to True once the
# drafts that were open when the changelogs arrived have merged.
REQUIRED = False

NAME = "CHANGELOG.md"
FIELDS = ("What", "Why", "Robot test")
VERSION_HEADING = re.compile(r"^## (\d[^\s,]*)")
PROJECT_VERSION = re.compile(r'^version\s*=\s*"([^"]+)"', re.MULTILINE)  # tomllib needs Python 3.11


def sections(text: str) -> list[tuple[str, list[str]]]:
    """Each version's heading and lines, in the file's order. Other headings end a section."""
    found: list[tuple[str, list[str]]] = []
    inside = False
    for line in text.splitlines():
        if line.startswith("## "):
            match = VERSION_HEADING.match(line)
            inside = match is not None
            if match:
                found.append((match.group(1), []))
        elif inside:
            found[-1][1].append(line)
    return found


def read(folder: Path) -> list[tuple[str, list[str]]] | None:
    path = folder / NAME
    return sections(path.read_text(encoding="utf-8")) if path.exists() else None


def unit_problems(root: Path, units: list[dict[str, Any]]) -> list[str]:
    """UNO units whose current version has no complete entry at the top."""
    problems = []
    for unit in units:
        if unit["firmware"] != "uno":
            continue
        entries = read(root / unit["path"])
        where = f"{unit['path']}/{NAME}"
        if entries is None:
            problems.append(f"{where} is missing")
            continue
        if not entries or entries[0][0] != unit["version"]:
            problems.append(f"{where}: its first entry should be version {unit['version']}")
        for version, lines in entries:
            missing = [f for f in FIELDS if not any(re.match(rf"- \*\*{f}:\*\* \S", line) for line in lines)]
            if missing:
                problems.append(f"{where}: {version} doesn't say: {', '.join(missing)}")
    return problems


def components(root: Path) -> dict[str, str]:
    """The folder and version of each component with one changelog: conq, and every firmware but the UNO's."""
    found = {}
    project = root / "host" / "pyproject.toml"
    if project.exists():
        match = PROJECT_VERSION.search(project.read_text(encoding="utf-8"))
        found["host"] = match.group(1) if match else "unknown"
    for path in sorted((root / "firmware").glob("*/VERSION")):
        if path.parent.name != "uno":
            found[path.parent.relative_to(root).as_posix()] = path.read_text(encoding="utf-8").strip()
    return found


def is_code(folder: str, name: str) -> bool:
    """Whether a changed file is the component's code, rather than its tests or docs."""
    if folder == "host":
        return name.startswith("host/src/")
    return name.startswith(f"{folder}/") and not name.endswith(".md") and "/tests/" not in name


def component_problems(root: Path, changed: list[str]) -> list[str]:
    """Components without an entry for their version, or whose code is in `changed` and changelog isn't."""
    problems = []
    for folder, version in components(root).items():
        where = f"{folder}/{NAME}"
        entries = read(root / folder)
        if entries is None:
            problems.append(f"{where} is missing")
        elif not entries or entries[0][0] != version:
            problems.append(f"{where}: its first entry should be version {version}")
        elif where not in changed and any(is_code(folder, name) for name in changed):
            problems.append(f"{where}: the code changed, but the changelog didn't")
    return problems
