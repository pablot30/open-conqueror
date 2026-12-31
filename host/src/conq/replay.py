"""Replaying a recording: turns the JSON Lines log of a session into one web
page with every signal on one timeline (D9), or into CSV files for other tools.
It can also show two runs on the same charts.

The page is a single file that needs nothing else: no internet, no server and
nothing installed. Everything read here is untrusted: sizes are bounded, lines
that don't fit are counted and left out, and the page only shows text as text.
"""

from __future__ import annotations

import csv
import json
import math
from collections import Counter
from importlib import resources
from pathlib import Path
from typing import Any, Iterable

from . import modes, protocol

MAX_FILE_BYTES = 100_000_000
MAX_MESSAGE = 200  # the robot's longest message is under 60 characters
MAX_NOTE = 500
MAX_EVENTS = 2000  # in the page's list; the longest real recording has under 100
MAX_CHECKS = 500
# Longer than this without a new value, and the page shows a gap: the slowest
# messages come once a second.
GAP_S = 2.5
# conq resends a command every 100 ms, and the robot drops it after 300 ms (S3).
COMMAND_HOLD_S = 0.35

GOOD, ACTIVE, NEUTRAL, HELD, BAD = "good", "active", "neutral", "held", "bad"


class ReplayError(ValueError):
    pass


# --- Reading ----------------------------------------------------------------

def parse_line(line: str) -> tuple[float, str, str] | None:
    """One line of a log as (time, direction, text), or None if it isn't usable."""
    try:
        row = json.loads(line)
        t, direction, text = row["t"], row["dir"], row["msg"]
        usable = (type(t) in (int, float) and 0 <= t < 1e7 and isinstance(text, str)
                  and direction in ("rx", "tx", "note")
                  and len(text) <= (MAX_NOTE if direction == "note" else MAX_MESSAGE))
    except (ValueError, KeyError, TypeError, RecursionError):
        return None
    return (float(t), direction, text) if usable else None


def read_log(path: Path) -> tuple[list[tuple[float, str, str]], int]:
    """The messages of one log in time order, and how many lines couldn't be
    read, such as the last one after a crash."""
    if path.stat().st_size > MAX_FILE_BYTES:
        raise ReplayError(f"{path.name} is over {MAX_FILE_BYTES // 1_000_000} MB")
    messages, skipped = [], 0
    with path.open(encoding="utf-8", errors="replace") as lines:
        for line in lines:
            if not line.strip():
                continue
            message = parse_line(line)
            if message is None:
                skipped += 1
            else:
                messages.append(message)
    messages.sort(key=lambda m: m[0])
    return messages, skipped


def find_logs(path: Path) -> list[Path]:
    """The logs of a recording: one .jsonl file, or a run folder as `conq test`
    writes it, with its logs in logs/ (or beside report.json, in early runs)."""
    if path.is_file():
        return [path]
    logs = sorted((path / "logs").glob("*.jsonl")) or sorted(path.glob("*.jsonl"))
    if not logs:
        raise ReplayError(f"no recording in {path}: expected a .jsonl file, or a folder with logs/*.jsonl")
    return logs


def run_folder(log: Path) -> Path:
    folder = log.resolve().parent
    return folder.parent if folder.name == "logs" else folder


def read_reports(folder: Path) -> dict[str, dict[str, Any]]:
    """The run's test reports by test name; empty without a readable report.json."""
    path = folder / "report.json"
    try:
        if path.stat().st_size > MAX_FILE_BYTES:
            return {}
        reports = json.loads(path.read_text(encoding="utf-8"))["reports"]
        return {r["test"]: r for r in reports if isinstance(r["test"], str)}
    except (OSError, ValueError, KeyError, TypeError, RecursionError):
        return {}


# --- Decoding ---------------------------------------------------------------

class Lane:
    """A row of coloured spans, for values that hold until they change."""

    def __init__(self, title: str, hold: float = GAP_S) -> None:
        self.title = title
        self.hold = hold  # how long a value lasts without being repeated
        self.spans: list[list[Any]] = []  # [start, end, label, tone]

    def add(self, t: float, label: str, tone: str) -> bool:
        """Adds a value, and says whether it differs from the one before."""
        last = self.spans[-1] if self.spans else None
        if last:
            fresh = t - last[1] <= self.hold
            if fresh:
                last[1] = t
            if fresh and last[2] == label:
                return False
        self.spans.append([t, t, label, tone])
        return True

    def data(self, start: int = 0) -> list[list[Any]]:
        """The spans from this one on, each long enough to see."""
        return [[a, b if b > a else a + 0.05, label, tone] for a, b, label, tone in self.spans[start:]]


class Decoder:
    """Collects one recording's signals, lanes and events from its messages."""

    def __init__(self) -> None:
        self.series: dict[str, tuple[list[float], list[float | None]]] = {}
        self.lanes: dict[str, Lane] = {}
        self.events: list[list[Any]] = []  # [time, kind, text]
        self.unknown: Counter[str] = Counter()
        self.version: dict[str, str] = {}
        self._turned: float | None = None  # degrees since the first heading
        self._heading: float | None = None
        self._health: dict[str, int] = {}
        self._battery_status = 0  # valid, until the robot says otherwise
        self._distance_valid = True  # the same for the ultrasonic
        self._scan_t: float | None = None  # the running scan's last reading

    # Building blocks

    def value(self, key: str, t: float, value: float | None) -> None:
        times, values = self.series.setdefault(key, ([], []))
        if times and t - times[-1] > GAP_S and values[-1] is not None:
            times.append(times[-1] + 0.001)
            values.append(None)
        times.append(t)
        values.append(None if value is None else round(value, 3))

    def lane(self, title: str, t: float, label: str, tone: str, hold: float = GAP_S) -> bool:
        return self.lanes.setdefault(title, Lane(title, hold)).add(t, label, tone)

    def event(self, t: float, kind: str, text: str) -> None:
        self.events.append([t, kind, text])

    # Messages

    def feed(self, t: float, direction: str, text: str) -> None:
        if direction == "note":
            self.event(t, "note", text)
            return
        kind, values = protocol.parse_message(text)
        handlers = self.FROM_ROBOT if direction == "rx" else self.TO_ROBOT
        handler = handlers.get(kind)
        if handler is None or not handler(self, t, values):
            self.unknown[f"{'from' if direction == 'rx' else 'to'} the robot: {kind[:20]}"] += 1

    def _telemetry(self, t: float, values: list[str]) -> bool:
        m = protocol.parse_telemetry(values)
        if m is None:
            return False
        self.value("left_pwm", t, m.left_pwm)
        self.value("right_pwm", t, m.right_pwm)
        if m.battery_status is not None:  # protocols 2 to 7; later ones say it in the health message
            self._battery_status = m.battery_status
        self.value("battery_v", t, m.battery_mv / 1000 if self._battery_status == 0 else None)
        if m.longest_frame_us is not None:
            self.value("longest_frame_ms", t, m.longest_frame_us / 1000)
        self.lane("Robot", t, m.state_name, {1: ACTIVE, 2: HELD}.get(m.state, NEUTRAL))
        faults = {**modes.FAULTS, **protocol.FAULTS}
        known = sum(faults)
        names = ([name for bit, name in faults.items() if m.faults & bit]
                 + ([f"unknown fault {m.faults & ~known}"] if m.faults & ~known else []))
        had = any(tone == BAD for *_, tone in self.lanes["Faults"].spans[-1:]) if "Faults" in self.lanes else False
        if self.lane("Faults", t, ", ".join(names) or "none", BAD if names else NEUTRAL) and (names or had):
            self.event(t, "fault", f"Fault: {', '.join(names)}" if names else "Faults cleared")
        return True

    def _sensors(self, t: float, values: list[str]) -> bool:
        m = protocol.parse_sensors(values)
        if m is None:
            return False
        valid = m.gyro_status == 0
        heading = m.heading_cdeg / 100
        if valid:
            # The robot's heading wraps at 360, so follow the shorter way round.
            if self._heading is None or self._turned is None:
                self._turned = 0.0
            else:
                self._turned += (heading - self._heading + 180) % 360 - 180
            self._heading = heading
        self.value("turned_deg", t, self._turned if valid else None)
        self.value("turn_rate_dps", t, m.rate_cdps / 100 if valid else None)
        if m.distance_mm is not None:  # only a valid distance is a measurement
            self._distance_valid = m.distance_status == 0
            self.value("distance_cm", t, m.distance_mm / 10 if self._distance_valid else None)
        if m.hold is not None:
            holding = m.hold in (1, 2)
            self.value("correction_percent", t, (m.correction_permille or 0) / 10 if holding else None)
            self.lane("Heading hold", t, str(m.hold_name), {0: NEUTRAL, 1: ACTIVE}.get(m.hold, BAD))
        return True

    def _health_message(self, t: float, values: list[str]) -> bool:
        m = protocol.parse_health(values)
        if m is None:
            return False
        self.value("longest_frame_ms", t, m.longest_frame_us / 1000)
        self._battery_status = m.battery_status
        for name, state in m.events.items():
            before = self._health.get(name)
            if state != before and 2 in (state, before):
                self.event(t, "fault", f"Self-monitoring: {name} "
                                       f"{protocol.EVENT_STATES.get(state, state)}")
            self._health[name] = state
        return True

    def _line(self, t: float, values: list[str]) -> bool:
        m = protocol.parse_line_sample(values)
        if m is None:
            return False
        self.value("line_left", t, m.left)
        self.value("line_middle", t, m.middle)
        self.value("line_right", t, m.right)
        self.lane("Line tracking", t, m.phase_name,
                  {protocol.LINE_FOLLOWING: GOOD, 6: HELD, 7: HELD}.get(m.phase, ACTIVE))
        return True

    def _line_result(self, t: float, values: list[str]) -> bool:
        m = protocol.parse_line_result(values)
        if m is not None:
            self.event(t, "result", f"Line tracking ended: {m.result_name}")
        return m is not None

    def _mode(self, t: float, values: list[str]) -> bool:
        m = modes.numbers(values, 5)
        if m is None:
            return False
        _, mode, phase, distance_mm, filtered_mm = m
        name = modes.MODE_PHASES.get(mode, {}).get(phase, f"phase {phase}")
        tone = NEUTRAL if phase == 1 else GOOD if phase == 2 and mode in modes.BY_DISTANCE else ACTIVE
        self.lane("Mode", t, f"{modes.mode_name(mode)}: {name}", tone)
        # Only the sensor message says whether pings are valid, once a second while a mode runs.
        self.value("distance_cm", t, distance_mm / 10 if self._distance_valid and distance_mm > 0 else None)
        self.value("filtered_cm", t, filtered_mm / 10 if filtered_mm > 0 else None)
        if mode != modes.MODE_SCAN or phase == 1:
            self._scan_t = None  # the next reading begins a new scan
        else:
            angle = modes.numbers(values[5:], 1)
            if angle is None:
                return False
            # Always both, so that the map can pair them by their place in the list.
            # Nothing in both separates two scans.
            fresh = self._scan_t is None or t - self._scan_t > GAP_S
            for key, value in (("scan_angle_deg", angle[0]), ("scan_distance_cm", distance_mm / 10 or None)):
                times, readings = self.series.setdefault(key, ([], []))
                if fresh and times:
                    times.append(t)
                    readings.append(None)
                times.append(t)
                readings.append(value)
            self._scan_t = t
        return True

    def _mode_result(self, t: float, values: list[str]) -> bool:
        m = modes.numbers(values, 3)
        if m is None:
            return False
        _, mode, result = m
        self._scan_t = None
        self.event(t, "result", f"{modes.mode_name(mode).capitalize()} ended: "
                                f"{modes.MODE_RESULTS.get(result, f'result {result}')}")
        return True

    def _check_report(self, t: float, values: list[str]) -> bool:
        m = modes.numbers(values, 5)
        if m is None:
            return False
        _, failed, untested, left, right = m
        self.event(t, "fault" if failed else "result", modes.describe_check(failed, untested, left, right))
        return True

    def _move_result(self, t: float, values: list[str]) -> bool:
        m = protocol.parse_move_result(values)
        if m is not None:
            self.event(t, "result", f"Move ended: {m.describe()}")
        return m is not None

    def _ir(self, t: float, values: list[str]) -> bool:
        m = protocol.parse_ir(values)
        if m is not None:
            self.event(t, "remote", f"Remote: {m.describe()}")
        return m is not None

    def _calibration(self, t: float, values: list[str]) -> bool:
        m = protocol.parse_calibration(values)
        if m is not None:
            self.event(t, "result", "Line sensors' calibration: " + " / ".join(m.describe().splitlines()))
        return m is not None

    def _version(self, t: float, values: list[str]) -> bool:
        self.version = dict(zip(("version", "commit", "protocol"), values))
        return bool(values)

    def _refused(self, t: float, values: list[str]) -> bool:
        self.event(t, "fault", "The robot didn't understand a message")
        return True

    def _link_status(self, t: float, values: list[str]) -> bool:
        m = protocol.parse_link_status(values)
        if m is not None:
            self.lane("Wi-Fi", t, protocol.LINK_STATES.get(m.state, str(m.state)), NEUTRAL if m.connected else BAD)
        return m is not None

    def _quiet(self, t: float, values: list[str]) -> bool:
        return True  # nothing worth showing

    def _command(self, t: float, label: str, tone: str = ACTIVE) -> bool:
        self.lane("Command", t, label, tone, COMMAND_HOLD_S)
        return True

    def _drive(self, t: float, values: list[str]) -> bool:
        if len(values) != 2:
            return False
        if values == ["0", "0"]:
            return self._command(t, "neutral", NEUTRAL)
        return self._command(t, f"drive {values[0]}% / {values[1]}%")

    def _move(self, t: float, values: list[str]) -> bool:
        if len(values) != 4:
            return False
        _, kind, value, speed = values
        if kind == str(protocol.MOVE_TURN):
            return self._command(t, f"turn {value}° at {speed}°/s")
        try:
            return self._command(t, f"straight {int(value) / 10:g} s at {speed}%")
        except ValueError:
            return False

    def _follow_line(self, t: float, values: list[str]) -> bool:
        return len(values) == 2 and self._command(t, f"follow the line at {values[1]}%")

    def _run_mode(self, t: float, values: list[str]) -> bool:
        m = modes.numbers(values, 3)
        if m is None or len(values) != 3:
            return False
        _, mode, speed = m
        return self._command(t, modes.mode_name(mode) + (f" at {speed}%" if mode in modes.BY_DISTANCE else ""))

    def _stop(self, t: float, values: list[str]) -> bool:
        self.event(t, "command", "Stop sent")
        return self._command(t, "stop", HELD)

    def _camera(self, t: float, values: list[str]) -> bool:
        if len(values) not in (2, 3):
            return False
        self.event(t, "command", f"Camera to pan {values[0]}°, tilt {values[1]}°")
        return True

    FROM_ROBOT = {"T": _telemetry, "G": _sensors, "H": _health_message, "L": _line, "F": _line_result,
                  "R": _move_result, "K": _ir, "C": _calibration, "V": _version, "E": _refused,
                  "A": _mode, "Z": _mode_result, "Q": _check_report,
                  "W": _link_status, "WV": _quiet, "OK": _quiet}
    TO_ROBOT = {"D": _drive, "M": _move, "L": _follow_line, "A": _run_mode, "S": _stop, "P": _camera,
                "V": _quiet, "C": _quiet, "WV": _quiet}


# --- What the page shows ----------------------------------------------------

# Each chart: title, unit, its signals as (key, name), and how to draw it.
# span: the smallest range the axis covers, so noise doesn't look like a signal.
CHARTS: list[dict[str, Any]] = [
    {"title": "Motor power, forward up", "unit": "PWM", "signals": [("left_pwm", "left"), ("right_pwm", "right")],
     "step": True, "zero": True, "span": 100},
    {"title": "Turned since the start, left up", "unit": "°", "signals": [("turned_deg", "")], "span": 10},
    {"title": "Turn rate, left up", "unit": "°/s", "signals": [("turn_rate_dps", "")], "zero": True, "span": 10},
    {"title": "Heading hold's correction, left up", "unit": "%", "signals": [("correction_percent", "")],
     "zero": True, "span": 5},
    {"title": "Ultrasonic distance", "unit": "cm",
     "signals": [("distance_cm", "last ping"), ("filtered_cm", "as the mode uses it")], "zero": True, "span": 20},
    {"title": "Line sensors, darker up", "unit": "%",
     "signals": [("line_left", "left"), ("line_right", "right"), ("line_middle", "middle")], "zero": True, "span": 100},
    {"title": "Battery", "unit": "V", "signals": [("battery_v", "")], "span": 0.5},
    {"title": "Longest 10 ms frame", "unit": "ms", "signals": [("longest_frame_ms", "")], "zero": True, "span": 6,
     "limit": 5, "limit_name": "limit (T2)"},
    # Not a chart: the page draws a map from it.
    {"title": "Scan", "unit": "", "signals": [("scan_angle_deg", "angle"), ("scan_distance_cm", "distance")],
     "span": 1, "map": True},
]


LANES = ("Command", "Robot", "Mode", "Line tracking", "Heading hold", "Faults", "Wi-Fi")


def newer_protocol(version: dict[str, str]) -> bool:
    """Whether the recording is from a protocol this conq can't read. Older ones it reads."""
    robot = protocol.reported_protocol(list(version.values()))
    return robot is not None and robot > max(protocol.PROTOCOL_VERSION, modes.READS_PROTOCOL)


def _text(value: Any, limit: int = MAX_NOTE) -> str:
    return "" if value is None else str(value)[:limit]


def recording(log: Path, report: dict[str, Any] | None = None) -> dict[str, Any]:
    """Everything the page shows about one log, ready for JSON."""
    messages, skipped = read_log(log)
    decoder = Decoder()
    for t, direction, text in messages:
        decoder.feed(t, direction, text)
    charts = []
    for chart in CHARTS:
        signals = [{"key": key, "name": name, "t": decoder.series[key][0], "v": decoder.series[key][1]}
                   for key, name in chart["signals"] if key in decoder.series
                   and any(v is not None for v in decoder.series[key][1])]
        if signals:
            charts.append({**chart, "signals": signals})
    lanes = [{"title": name, "hold": lane.hold, "spans": lane.data()}
             for name in LANES if (lane := decoder.lanes.get(name))]
    report = report or {}
    results = report.get("results")
    return {
        "name": log.stem,
        "duration": math.ceil(messages[-1][0] * 10) / 10 if messages else 0,
        "messages": len(messages),
        "skipped": skipped,
        "unknown": dict(decoder.unknown.most_common(20)),
        "firmware": decoder.version,
        "newer_protocol": newer_protocol(decoder.version),
        "started": _text(report.get("started"), 40),
        "status": _text(report.get("status"), 20),
        "checks": [[_text(r.get("check")), _text(r.get("status"), 20), _text(r.get("detail"))]
                   for r in results[:MAX_CHECKS] if isinstance(r, dict)] if isinstance(results, list) else [],
        "charts": charts,
        "lanes": lanes,
        "events": decoder.events[:MAX_EVENTS],
        "events_left_out": max(0, len(decoder.events) - MAX_EVENTS),
    }


def load(path: Path) -> dict[str, Any]:
    """A run: every recording in the folder, or the one file given."""
    logs = find_logs(path)
    folder = run_folder(logs[0])
    reports = read_reports(folder)
    return {"run": folder.name, "recordings": [recording(log, reports.get(log.stem)) for log in logs]}


# --- Comparing two runs ------------------------------------------------------

def _named(texts: Iterable[tuple[float, str]]) -> dict[tuple[str, int], float]:
    """Times by text and by how often that text came before, so that repeated steps pair up in order."""
    seen: Counter[str] = Counter()
    times = {}
    for t, text in texts:
        times[text, seen[text]] = t
        seen[text] += 1
    return times


def moments(a: dict[str, Any], b: dict[str, Any]) -> list[list[Any]]:
    """Where two recordings can be lined up, as [label, time in a, time in b]:
    the test's steps that both have, the first command that moves the robot,
    and the start. The best comes first."""
    steps_a, steps_b = (_named((t, text) for t, kind, text in item["events"] if kind == "note") for item in (a, b))
    found = [[text + (f" ({n + 1})" if n else ""), t, steps_b[text, n]]
             for (text, n), t in steps_a.items() if (text, n) in steps_b]
    first = [next((span[0] for lane in item["lanes"] if lane["title"] == "Command"
                   for span in lane["spans"] if span[3] == ACTIVE), None) for item in (a, b)]
    if None not in first:
        found.append(["the first drive command", *first])
    return found + [["the start of the recording", 0, 0]]


def _pair(a: dict[str, Any], b: dict[str, Any]) -> dict[str, Any]:
    """Recording a, with what b has for each chart, lane and check beside it."""
    signals_a, signals_b = ({s["key"]: s for chart in item["charts"] for s in chart["signals"]} for item in (a, b))
    lanes_a, lanes_b = ({lane["title"]: lane for lane in item["lanes"]} for item in (a, b))
    none: dict[str, Any] = {"t": [], "v": []}
    charts = []
    for chart in CHARTS:
        signals = [{"key": key, "name": name, "t": signals_a.get(key, none)["t"], "v": signals_a.get(key, none)["v"],
                    "other": {k: signals_b.get(key, none)[k] for k in ("t", "v")}}
                   for key, name in chart["signals"] if key in signals_a or key in signals_b]
        if signals:
            charts.append({**chart, "signals": signals})
    lanes = [{"title": title, "hold": (lanes_a.get(title) or lanes_b[title])["hold"],
              "spans": lanes_a[title]["spans"] if title in lanes_a else [],
              "other": lanes_b[title]["spans"] if title in lanes_b else []}
             for title in LANES if title in lanes_a or title in lanes_b]
    checks_a, checks_b = ({key: item["checks"][int(i)] for key, i in
                           _named((i, check[0]) for i, check in enumerate(item["checks"])).items()} for item in (a, b))
    checks = [[key[0], *checks_a.get(key, ["", "", ""])[1:], *checks_b.get(key, ["", "", ""])[1:]]
              for key in dict.fromkeys([*checks_a, *checks_b])]
    other = {key: value for key, value in b.items() if key not in ("charts", "lanes", "checks")}
    return {**a, "charts": charts, "lanes": lanes, "checks": checks, "other": other, "moments": moments(a, b)}


def compare(a: dict[str, Any], b: dict[str, Any]) -> dict[str, Any]:
    """Two runs as one: the recordings that both have, by test name. Two single
    recordings are compared whatever their names are."""
    ours, theirs = ({item["name"]: item for item in run["recordings"]} for run in (a, b))
    if len(ours) == len(theirs) == 1:
        pairs = [(a["recordings"][0], b["recordings"][0])]
    else:
        pairs = [(ours[name], theirs[name]) for name in ours if name in theirs]
    if not pairs:
        raise ReplayError(f"{a['run']} and {b['run']} have no test in common")
    used_a, used_b = {x["name"] for x, _ in pairs}, {y["name"] for _, y in pairs}
    return {"run": a["run"], "other": b["run"], "recordings": [_pair(x, y) for x, y in pairs],
            "only": [[name for name in ours if name not in used_a], [name for name in theirs if name not in used_b]]}


def page(run: dict[str, Any], connect: str = "'none'") -> str:
    """The whole page as one HTML document. connect: what its policy lets it
    talk to, which is nothing except in `conq live`."""
    template = resources.files("conq").joinpath("replay.html").read_text(encoding="utf-8")
    # "<" can't appear in the data, so a message can't close the script element.
    data = json.dumps(run, allow_nan=False, separators=(",", ":")).replace("<", "\\u003c")
    return template.replace("__CONNECT__", connect, 1).replace("__RECORDINGS__", data, 1)


def write_csv(run: dict[str, Any], folder: Path) -> list[Path]:
    """One CSV file per recording: a time column in seconds and one column per
    signal. A cell is empty when that signal had no new value then."""
    folder.mkdir(parents=True, exist_ok=True)
    paths = []
    for item in run["recordings"]:
        signals = [s for chart in item["charts"] for s in chart["signals"]]
        rows: dict[float, dict[str, float]] = {}
        for signal in signals:
            for t, v in zip(signal["t"], signal["v"]):
                if v is not None:
                    rows.setdefault(t, {})[signal["key"]] = v
        path = folder / f"{item['name']}.csv"
        with path.open("w", encoding="utf-8", newline="") as out:
            writer = csv.DictWriter(out, ["time_s"] + [s["key"] for s in signals])
            writer.writeheader()
            writer.writerows({"time_s": t, **rows[t]} for t in sorted(rows))
        paths.append(path)
    return paths


def latest_run(folders: Iterable[Path]) -> Path:
    """The newest run that `conq test` wrote; its folders are named by time."""
    runs = sorted((f for f in folders if f.is_dir()), key=lambda f: f.name)
    for run in reversed(runs):
        try:
            find_logs(run)
            return run
        except ReplayError:
            continue
    raise ReplayError("no test run in build/robot-tests: give a recording, a .jsonl file or a run folder")
