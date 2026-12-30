"""Checks that the robot's messages only change together with the protocol version.

Used by `python scripts/dev.py protocol`. It reads the firmware's source, not a
running robot, and collects what a computer can observe: each message and its
fields, the numbers behind states and results, how often messages come, and
which commands the firmware takes. With a base it compares the two (decision
0012). It is strict on purpose: renaming what fills a field also counts as a
change, because a script can't tell that from a new meaning.

What it can't see: a value that changes inside a unit while its name stays, such
as a distance measured differently. Unit tests and review cover that.
"""

from __future__ import annotations

import importlib.util
import re
import shutil
import subprocess
import sys
from pathlib import Path
from typing import Any

SKETCH = "firmware/uno"
MAIN = f"{SKETCH}/uno.ino"
LINK = f"{SKETCH}/services/link/src/link.cpp"
# Commands and what the firmware makes of them. The link unit's tests run them.
COMMANDS = f"{SKETCH}/services/link/tests/commands.txt"
HOST = "host/src/conq/protocol.py"
README = "firmware/README.md"

# Every enum of the firmware is in one of these lists. The numbers of the first
# reach the computer; the value says where conq names them, if it does.
SENT_ENUMS: dict[str, str | None] = {
    "DriveState": "STATES", "EventId": "EVENTS", "EventStatus": "EVENT_STATES", "SignalStatus": "SIGNAL_STATUSES",
    "HoldState": "HOLD_STATES", "MoveKind": None, "MoveResult": "MOVE_RESULTS",
    "LinePhase": "LINE_PHASES", "LineResult": "LINE_RESULTS",
    # From the pull requests open on 2026-12-30 (#145, #146, #154).
    "ModeId": "MODE_NAMES", "ModeResult": "MODE_RESULTS", "AvoidPhase": "MODE_PHASES.2",
    "FollowPhase": "MODE_PHASES.3", "CheckPhase": "MODE_PHASES.4", "CheckPart": None,
    "ScanPhase": "MODE_PHASES.5",
}
INTERNAL_ENUMS = {"IrKind", "Key", "RemoteAction", "LedMode", "LineSeen", "Action", "BatteryLevel", "MonitorResult",
                  "CommandType", "Reaction", "Phase"}
NOT_SENT = {"kNone", "kIdle", "kCount"}  # placeholders that conq needs no name for

ENUM = re.compile(r"\benum\s+(?:class\s+)?(\w+)\s*(?::\s*\w+\s*)?\{([^}]*)\}")
CONSTANT = re.compile(r"\bconst\s+\w+\s+(k\w+)\s*=\s*(-?\w+)\s*;")
VERSIONS = {MAIN: re.compile(r"kProtocolVersion\s*=\s*(\d+)"),
            HOST: re.compile(r"^PROTOCOL_VERSION\s*=\s*(\d+)", re.MULTILINE),
            README: re.compile(r"This is protocol version (\d+)")}


class CheckError(Exception):
    pass


# --- Reading ----------------------------------------------------------------

def is_source(path: str) -> bool:
    return (path.startswith(f"{SKETCH}/") and path.endswith((".h", ".cpp", ".ino"))
            and "/tests/" not in path and "/generated/" not in path)


def read_folder(root: Path) -> dict[str, str]:
    """The files the check needs, by path, from the working tree."""
    paths = [p.relative_to(root).as_posix() for p in (root / SKETCH).rglob("*") if p.is_file()]
    wanted = [p for p in paths if is_source(p)] + [p for p in (COMMANDS, HOST, README) if (root / p).is_file()]
    return {p: (root / p).read_text(encoding="utf-8") for p in wanted}


def git(root: Path, *args: str) -> str:
    tool = shutil.which("git")
    if tool is None:
        raise CheckError("git not found")
    proc = subprocess.run([tool, *args], cwd=root, capture_output=True, text=True, encoding="utf-8", check=False)
    if proc.returncode != 0:
        raise CheckError(f"git {args[0]}: {proc.stderr.strip()}")
    return proc.stdout


def read_ref(root: Path, ref: str) -> dict[str, str]:
    """The same files from a git ref."""
    commit = git(root, "rev-parse", "--verify", "--end-of-options", f"{ref}^{{commit}}").strip()
    paths = git(root, "ls-tree", "-r", "--name-only", commit, "--", SKETCH, HOST, README).splitlines()
    return {p: git(root, "show", f"{commit}:{p}") for p in paths if is_source(p) or p in (COMMANDS, HOST, README)}


# --- What a computer can observe ----------------------------------------------

def code_only(text: str) -> str:
    """The code without comments. Strings stay whole, whatever they hold."""
    return re.sub(r'("(?:\\.|[^"\\\n])*"|\'(?:\\.|[^\'\\\n])*\')|//[^\n]*|/\*.*?\*/',
                  lambda m: m.group(1) or " ", text, flags=re.DOTALL)


def tidy(expression: str) -> str:
    return re.sub(r"\s+", "", expression.replace("static_cast<int32_t>", ""))


def call(text: str, start: int) -> str:
    """The arguments of the call whose opening bracket is at start."""
    depth = 0
    for i in range(start, len(text)):
        depth += {"(": 1, ")": -1}.get(text[i], 0)
        if depth == 0:
            return text[start + 1:i]
    raise CheckError("a call in the firmware's source has no closing bracket")


def number(text: str) -> int | None:
    try:
        return int(text.rstrip("uUlL"), 0)
    except ValueError:
        return None


def enum_values(body: str) -> dict[str, int]:
    values: dict[str, int] = {}
    following = 0
    for item in filter(None, (part.strip() for part in body.split(","))):
        name, _, given = (part.strip() for part in item.partition("="))
        value = number(given) if given else following
        if value is None:
            raise CheckError(f"can't read the value of {name} = {given}")
        values[name] = value
        following = value + 1
    return values


def enums(files: dict[str, str]) -> dict[str, dict[str, int]]:
    """Every enum of the firmware. The same name in two units is merged."""
    found: dict[str, dict[str, int]] = {}
    for path in sorted(filter(is_source, files)):
        for name, body in ENUM.findall(code_only(files[path])):
            found.setdefault(name, {}).update(enum_values(body))
    return found


def fault_bits(main: str) -> dict[int, str]:
    """The bits of telemetry's faults, with the condition that sets each."""
    return {int(bit, 16): tidy(condition) for condition, bit in
            re.findall(r"if \(([^{}]*)\) \{\s*flags \|= (0x[0-9A-Fa-f]+)U?;", main)}


def commands(text: str) -> dict[str, str]:
    """commands.txt: each command and what the firmware makes of it."""
    lines = (line.partition(" -> ") for line in text.splitlines() if line and not line.startswith("#"))
    return {body: outcome for body, _, outcome in lines}


def interface(files: dict[str, str]) -> dict[str, str]:
    """Everything the check compares, as a name and a value for each piece."""
    if MAIN not in files or LINK not in files:
        raise CheckError(f"{MAIN} or {LINK} is missing: tell scripts/protocolcheck.py where they went")
    code = {path: code_only(files[path]) for path in sorted(filter(is_source, files))}
    main, link = code[MAIN], code[LINK]
    seen: dict[str, str] = {}

    # Messages from the robot: MessageWriter's type, then its fields, up to send(), or to finish()
    # where the code closes the message itself.
    for text in code.values():
        for start in re.finditer(r"MessageWriter\s+(\w+)\('(.)'\)", text):
            end = re.compile(rf"\b{start.group(1)}\.finish\(\)|\bsend\({start.group(1)}\)").search(text, start.end())
            if end is None:
                raise CheckError(f"message {start.group(2)} is never sent or finished")
            part = text[start.end():end.start()]
            fields = [("each of " if m.group(1) == "for" else "") + tidy(call(part, m.end() - 1))
                      for m in re.finditer(r"\b(for) ?\(|\bfield\(", part)]
            name = f"message {{{start.group(2)}}}"
            seen[name] = " / ".join(filter(None, (seen.get(name), ", ".join(fields))))
    if not seen:
        raise CheckError("found no messages: does the firmware still build them with MessageWriter?")

    # Numbers given straight to a send function, such as the kinds of {K}.
    sent = {f"{m.group(1)}({tidy(call(main, m.end() - 1))})" for m in re.finditer(r"\b(send[A-Z]\w*)\(", main)}
    seen["numbers sent"] = ", ".join(sorted(s for s in sent if re.search(r"[(,]\d+U?(?=[,)])", s)))

    # How often messages come, with the constants' values rather than their names.
    constants = dict(CONSTANT.findall(main))
    for condition in re.finditer(r"\bif \(", main):
        text = call(main, condition.end() - 1)
        block = main[condition.end() + len(text) + 1:]
        message = re.match(r"\s*\{\s*(?:if \([^{}]*\) \{\s*)?(send\w+)\(", block)
        if "every(" in text and message:
            seen[f"timing of {message.group(1)}"] = tidy(re.sub(r"\bk\w+", lambda m: constants.get(m[0], m[0]), text))
    baud = re.search(r"Serial\.begin\((\w+)\)", main)
    seen["baud rate"] = constants.get(baud.group(1), baud.group(1)) if baud else "none"

    all_enums = enums(files)
    for name in SENT_ENUMS:
        if name in all_enums:
            seen[f"numbers of {name}"] = ", ".join(f"{v} {k}" for k, v in all_enums[name].items())
    seen["fault bits"] = ", ".join(f"{bit} {condition}" for bit, condition in fault_bits(main).items())

    # Commands to the robot: which exist here, and how each is read in commands.txt.
    seen["commands"] = ", ".join(sorted(set(all_enums.get("CommandType", {})) - {"kNone"}))
    seen["command words"] = ", ".join(sorted(set(
        re.findall(r"body\[0\] == '(.)'", link) + re.findall(r'equals\(body, ("(?:\\.|[^"\\])*")\)', link))))
    longest = [value for text in code.values() for name, value in CONSTANT.findall(text) if name == "kMaxBodyLength"]
    seen["longest command"] = ", ".join(longest)
    for body, outcome in commands(files.get(COMMANDS, "")).items():
        seen[f"command {{{body}}}"] = outcome
    return seen


def versions(files: dict[str, str]) -> dict[str, int | None]:
    found = {path: pattern.search(files.get(path, "")) for path, pattern in VERSIONS.items()}
    return {path: int(match.group(1)) if match else None for path, match in found.items()}


# --- Checks -------------------------------------------------------------------

def changes(old: dict[str, str], new: dict[str, str]) -> list[str]:
    """What a computer would notice. More examples in commands.txt aren't a
    change: a command that is really new shows up in the firmware's source."""
    found = []
    for name in sorted(old.keys() | new.keys()):
        if name.startswith("command {") and name not in old:
            continue
        if old.get(name) != new.get(name):
            found.append(f"{name}: was [{old.get(name, 'not there')}], now [{new.get(name, 'not there')}]")
    return found


def load_conq(root: Path) -> Any:
    """conq's protocol.py on its own, so the check needs nothing installed."""
    name = "conq_protocol_for_check"
    spec = importlib.util.spec_from_file_location(name, root / HOST)
    if spec is None or spec.loader is None:
        raise CheckError(f"can't load {HOST}")
    module = importlib.util.module_from_spec(spec)
    sys.modules[name] = module  # dataclasses look their module up here
    try:
        spec.loader.exec_module(module)
    finally:
        del sys.modules[name]
    return module


def names_in_conq(conq: Any, where: str) -> set[int]:
    name, _, key = where.partition(".")
    value = getattr(conq, name, {})
    if key:
        value = value.get(int(key), {})
    return set(range(len(value))) if isinstance(value, list) else set(value)


def disagreements(files: dict[str, str], conq: Any) -> list[str]:
    """Where the firmware, conq and the README don't match each other."""
    problems = []
    if len(set(versions(files).values())) != 1:
        problems.append("the protocol version differs: "
                        + ", ".join(f"{path} says {v or 'nothing'}" for path, v in versions(files).items()))
    found = enums(files)
    for name in sorted(found.keys() - SENT_ENUMS.keys() - INTERNAL_ENUMS):
        problems.append(f"new enum {name}: add it to SENT_ENUMS in scripts/protocolcheck.py if its numbers reach "
                        "the computer, or to INTERNAL_ENUMS if they don't")
    pairs = [(f"{name}'s numbers", {v for k, v in found[name].items() if k not in NOT_SENT},
              {v for k, v in found[name].items() if k != "kCount"}, where)
             for name, where in SENT_ENUMS.items() if where and name in found]
    bits = set(fault_bits(code_only(files[MAIN])))
    pairs.append(("the fault bits", bits, bits, "FAULTS"))
    for what, needed, allowed, where in pairs:
        named = names_in_conq(conq, where)
        if needed - named:
            problems.append(f"{what} {sorted(needed - named)} have no name in conq's {where}")
        if named - allowed:
            problems.append(f"conq's {where} names {sorted(named - allowed)}, which {what} don't have")
    seen = interface(files)
    letters = {name[9] for name in seen if name.startswith("message {")}
    letters |= {word.strip('"')[0] for word in seen["command words"].split(", ") if word.strip('"')[:1].isalpha()}
    for letter in sorted(letters):
        if not re.search(rf"`\{{{letter}[,}}]", files.get(README, "")):
            problems.append(f"{README} doesn't describe {{{letter}}}")
    return problems


def check(root: Path, base: str | None = None) -> dict[str, Any]:
    result: dict[str, Any] = {"ok": False, "version": None, "base_version": None, "changes": [], "problems": []}
    try:
        files = read_folder(root)
        result["version"] = version = versions(files)[MAIN]
        result["problems"] = problems = disagreements(files, load_conq(root))
        if base:
            before = read_ref(root, base)
            result["base_version"] = old = versions(before)[MAIN]
            earlier, now = interface(before), interface(files)
            if COMMANDS not in before:  # the base is older than this check
                now = {k: v for k, v in now.items() if not k.startswith("command {")}
            result["changes"] = changes(earlier, now)
            if old is not None and version is not None:
                if version < old:
                    problems.append(f"the protocol version went back from {old} to {version}")
                elif version == old and result["changes"]:
                    problems.append(
                        f"the messages differ from {base}, which already is protocol {old}: make this one {old + 1} in "
                        f"{', '.join(VERSIONS)}, and say in the README what changed. If the branch is only behind "
                        f"{base}, merge that first")
    except (CheckError, OSError) as error:
        result["problems"].append(str(error))
    result["ok"] = not result["problems"]
    return result


def as_text(result: dict[str, Any]) -> str:
    lines = [f"Protocol {result['version']}"
             + (f", and {result['base_version']} in the base" if result["base_version"] is not None else "")]
    lines += [f"  changed: {change}" for change in result["changes"]]
    lines += [f"PROBLEM: {problem}" for problem in result["problems"]]
    return "\n".join(lines if result["problems"] else lines + ["The firmware, conq and the README agree."])
