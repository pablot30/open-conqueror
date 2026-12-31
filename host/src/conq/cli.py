"""conq: drive, check and test the open-conqueror robot from the host computer.

Every command runs without a prompt (except `shell`), and --json prints one
JSON object for agents and scripts. The port is found automatically when only
one USB serial port is connected; otherwise give --port or set CONQ_PORT.
`conq test` copies every run to the archive folder set in conq.local.ini, at the
repo's root, or in CONQ_ARCHIVE.

The port is the robot's own USB cable, the Wi-Fi dongle, an Arduino UNO R4
WiFi (firmware/dongle/) that conq recognises by its USB IDs, or the robot's
own Wi-Fi network: --port tcp:192.168.4.1:100 once this computer has joined
the robot's ELEGOO-... network. Opening the robot's USB port restarts the UNO,
so each command waits about 2 s first. Over Wi-Fi the robot doesn't restart,
and commands report if the Wi-Fi link drops.
"""

from __future__ import annotations

import argparse
import configparser
import json
import os
import sys
import time
import webbrowser
from dataclasses import asdict
from datetime import datetime
from pathlib import Path
from typing import Any

from . import __version__, network, protocol, robottest, scan
from .link import PortError, Robot, choose_port, is_dongle, usb_ports

VERSION_WAIT_S = 0.5  # for the robot's version; without it, there's just no note


def repo_root() -> Path:
    """The repository this command runs in, found from the current folder,
    or from where the package lives when installed in editable mode."""
    for start in (Path.cwd(), Path(__file__).resolve()):
        for folder in (start, *start.parents):
            if (folder / "VERSION").is_file() and (folder / "tests" / "robot").is_dir():
                return folder
    return Path.cwd()


def local_config() -> Path:
    """This computer's own settings, which Git ignores."""
    return repo_root() / "conq.local.ini"


def output(args: argparse.Namespace, data: dict[str, Any], text: str) -> int:
    if args.json:
        print(json.dumps(data, indent=2))
    else:
        print(text)
    return 0 if data.get("ok", True) else 1


def connect(args: argparse.Namespace, log_path: Path | None = None) -> Robot:
    """Connects, and says if the robot speaks another protocol."""
    robot = Robot(choose_port(args.port), log_path)
    try:
        robot.wait_until_ready()
    except PortError:
        robot.close()
        raise
    robot.wait_for(lambda: robot.protocol_version, VERSION_WAIT_S)
    note = protocol.protocol_note(robot.protocol_version)
    if note:  # on stderr, so --json output stays one JSON object
        print(f"Note: {note}", file=sys.stderr)
    return robot


def link_note(robot: Robot) -> str:
    """A line for people when the Wi-Fi link dropped during a command."""
    if not robot.link_drops:
        return ""
    times = ", ".join(f"{t:.1f} s" for t in robot.link_drops)
    return f"\nWarning: the Wi-Fi link lost the robot at {times}; some messages may be missing."


# --- Commands ---------------------------------------------------------------

def cmd_ports(args: argparse.Namespace) -> int:
    ports = usb_ports()
    text = "\n".join(f"{p['port']}  {p['description']}{'  (Wi-Fi dongle)' if p['dongle'] else ''}"
                     for p in ports) or "No USB serial ports."
    return output(args, {"ok": True, "ports": ports}, text)


def cmd_version(args: argparse.Namespace) -> int:
    robot = connect(args)
    try:
        firmware = robot.version()
        dongle = robot.dongle_version() if robot.via_dongle else None
    finally:
        robot.close()
    data = {"ok": firmware is not None, "port": robot.port, "firmware": firmware, "conq": __version__,
            "link": robot.link_summary(), "dongle": dongle}
    text = (f"Firmware {firmware['version']} ({firmware['commit']}) on {robot.port}" if firmware
            else f"No answer from {robot.port}.")
    if robot.via_dongle:
        text += (f"\nThrough the Wi-Fi dongle {dongle['version']} ({dongle['commit']}), "
                 f"{robot.link.describe() if robot.link else 'link state unknown'}" if dongle
                 else "\nThrough the Wi-Fi dongle, which didn't report its version")
    text += link_note(robot)
    return output(args, data, text)


def cmd_status(args: argparse.Namespace) -> int:
    robot = connect(args)
    try:
        since = robot.now()
        time.sleep(args.seconds)
        samples = robot.telemetry(since)
        health = robot.health()
        sensors = robot.sensors(since)
    finally:
        robot.close()
    latest = samples[-1][1] if samples else None
    last_health = health[-1][1] if health else None
    last_sensors = sensors[-1][1] if sensors else None
    data = {"ok": latest is not None, "port": robot.port,
            "telemetry": latest.to_dict() if latest else None, "samples": len(samples),
            "health": last_health.to_dict() if last_health else None,
            "sensors": last_sensors.to_dict() if last_sensors else None,
            "link": robot.link_summary()}
    text = latest.describe() if latest else "No telemetry received."
    if last_sensors:
        text += "\nSensors: " + last_sensors.describe()
    if last_health:
        text += "\nHealth: " + last_health.describe()
    if robot.over_wifi and robot.link:
        text += "\nWi-Fi: " + robot.link.describe()
    text += link_note(robot)
    return output(args, data, text)


def cmd_drive(args: argparse.Namespace) -> int:
    left, right = protocol.direction_speeds(args.direction, args.speed)
    robot = connect(args)
    try:
        start = robot.now()
        robot.drive_for(left, right, args.seconds)
        time.sleep(0.3)
        samples = robot.telemetry(start)
    finally:
        robot.close()
    driving = [t for _, t in samples if t.state == 1]
    final = samples[-1][1] if samples else None
    data = {
        "ok": bool(driving) and final is not None and final.state != 1,
        "command": {"direction": args.direction, "speed": args.speed, "seconds": args.seconds,
                    "left": left, "right": right},
        "pwm_seen": sorted({(t.left_pwm, t.right_pwm) for t in driving}),
        "final": final.to_dict() if final else None,
        "link": robot.link_summary(),
    }
    text = (f"Drove {args.direction} at {args.speed}% for {args.seconds} s. PWM seen: {data['pwm_seen']}. "
            f"Now: {final.describe() if final else 'no telemetry'}") + link_note(robot)
    return output(args, data, text)


def move_output(args: argparse.Namespace, robot: Robot, command: dict[str, Any],
                result: protocol.MoveResult | None, what: str) -> int:
    """Readable or JSON output for a move. Only "done" is a success."""
    data = {"ok": result is not None and result.done, "command": command,
            "result": result.to_dict() if result else None, "link": robot.link_summary()}
    if result is None:
        data["error"] = "no result from the robot in time, so conq sent a stop"
        text = f"{what}: no result from the robot in time. Stop sent."
    else:
        text = f"{what}: {result.describe()}."
    return output(args, data, text + link_note(robot))


def cmd_turn(args: argparse.Namespace) -> int:
    protocol.turn_message(1, args.degrees, args.rate)  # a bad angle or rate fails before connecting
    robot = connect(args)
    try:
        robot.wait_for_gyro()
        result = robot.turn(args.degrees, args.rate)
    finally:
        robot.close()
    side = "left" if args.degrees > 0 else "right"
    return move_output(args, robot, {"move": "turn", "degrees": args.degrees, "rate_dps": args.rate}, result,
                       f"Turn {abs(args.degrees)} deg {side} at up to {args.rate} deg/s")


def cmd_straight(args: argparse.Namespace) -> int:
    protocol.straight_message(1, args.percent, args.seconds)
    robot = connect(args)
    try:
        robot.wait_for_gyro()
        result = robot.straight(args.percent, args.seconds)
    finally:
        robot.close()
    way = "forward" if args.percent > 0 else "backward"
    return move_output(args, robot, {"move": "straight", "percent": args.percent, "seconds": args.seconds}, result,
                       f"Straight {way} at {abs(args.percent)}% for {args.seconds:g} s")


def cmd_line(args: argparse.Namespace) -> int:
    protocol.line_message(1, args.speed)  # a bad speed fails before connecting
    if args.seconds <= 0:
        raise ValueError("the time to follow the line must be above 0")
    robot = connect(args)
    try:
        robot.wait_for_gyro()
        since = robot.now()
        result = robot.follow_line(args.speed, args.seconds)
        time.sleep(0.3)  # the last messages
        samples = [s for _, s in robot.line_samples(since)]
        calibration = next((protocol.parse_calibration(protocol.parse_message(m.body)[1])
                            for m in reversed(robot.received(since, "C"))), None)
    finally:
        robot.close()
    following = sum(1 for s in samples if s.phase == protocol.LINE_FOLLOWING)
    data = {"ok": result is None and following > 0, "command": {"speed": args.speed, "seconds": args.seconds},
            "result": result.result_name if result else "ran for the whole time",
            "following_s": round(following / 10, 1),
            "calibration": calibration.to_dict() if calibration else None, "link": robot.link_summary()}
    text = (f"Line tracking at {args.speed}%: {data['result']}. Following for about {data['following_s']} s."
            + (f"\n{calibration.describe()}" if calibration else ""))
    return output(args, data, text + link_note(robot))


def cmd_mode(args: argparse.Namespace) -> int:
    """`conq avoid` and `conq follow`: runs a mode that drives by distance, and says where the time went."""
    protocol.mode_message(1, args.mode, args.speed)  # a bad speed fails before connecting
    if args.seconds <= 0:
        raise ValueError("the time to run must be above 0")
    robot = connect(args)
    try:
        robot.wait_for_gyro()
        since = robot.now()
        result = robot.run_mode(args.mode, args.speed, args.seconds)
        time.sleep(0.3)  # the last messages
        samples = [s for _, s in robot.mode_samples(since)]
    finally:
        robot.close()
    phases: dict[str, float] = {}
    for sample in samples:
        phases[sample.phase_name] = round(phases.get(sample.phase_name, 0.0) + 0.1, 1)
    data = {"ok": result is None and bool(samples), "command": {"speed": args.speed, "seconds": args.seconds},
            "mode": protocol.MODE_NAMES[args.mode],
            "result": result.result_name if result else "ran for the whole time" if samples else "it never started",
            "phases_s": phases, "link": robot.link_summary()}
    text = (f"{data['mode'].capitalize()} at {args.speed}%: {data['result']}. "
            + ", ".join(f"{name} {seconds:.1f} s" for name, seconds in phases.items()))
    return output(args, data, text + link_note(robot))


def cmd_scan(args: argparse.Namespace) -> int:
    """`conq scan`: turns the robot once and draws what is around it (F21)."""
    robot = connect(args)
    try:
        robot.wait_for_gyro()
        result, found = robot.scan()
    finally:
        robot.close()
    near = scan.nearest(found)
    data = {"ok": result is not None and result.result == protocol.MODE_SCANNED
            and any(r.distance_mm is not None for r in found),
            "result": result.result_name if result else "it didn't finish",
            "range_mm": protocol.SCAN_RANGE_MM, "nearest": asdict(near) if near else None,
            "readings": [asdict(r) for r in found], "link": robot.link_summary()}
    silent = sum(1 for r in found if r.distance_mm is None)
    lines = [f"Scan: {data['result']}. {len(found)} readings, {silent} without an echo.",
             f"Nearest: {(near.distance_mm or 0) / 10:.0f} cm from the sensor, {scan.direction(near.angle_deg)}."
             if near else "It heard nothing within 4 m.", scan.draw(found)]
    return output(args, data, "\n".join(filter(None, lines)) + link_note(robot))


CHECK_HINTS = {
    "battery": "low, or its reading is wrong: see `conq status`, and charge it",
    "gyro": "it doesn't answer, is frozen, or the robot was moved while it stood still",
    "ultrasonic": "no echoes: check its plug, and that it doesn't face cloth",
    "line sensor": "nothing is connected, or it never saw a light floor",
    "track": "it didn't turn the robot the right way: check its motor's plug and that nothing holds it",
}


def cmd_check(args: argparse.Namespace) -> int:
    """`conq check`: the robot tests its own parts and says which passed (F20)."""
    robot = connect(args)
    try:
        try:
            robot.wait_for_gyro()
        except PortError:
            pass  # a gyro that never gets ready is something the check reports
        result, report = robot.self_check()
    finally:
        robot.close()
    ended = result.result_name if result else "it didn't finish"
    if result is not None and report is None and result.result == protocol.MODE_CHECKED:
        ended = "checked, but its report was lost: run it again"
    parts = report.parts if report else {}
    data = {"ok": report is not None and report.passed, "result": ended, "parts": parts,
            "power_percent": {"left": report.left_percent, "right": report.right_percent} if report else None,
            "only_you_can_see": ["camera servos", "LED"], "link": robot.link_summary()}
    lines = [f"Self-check: {ended}."]
    for name, state in parts.items():
        hint = next((text for key, text in CHECK_HINTS.items() if name.endswith(key)), "")
        lines.append(f"  {state.upper():<10}  {name}" + (f": {hint}" if state == "failed" else ""))
    if report:
        lines.append(f"Power that turned it: left track {report.left_percent}%, right track {report.right_percent}%.")
        lines.append("Only you can judge the camera (left, right, up, down) and the LED (red, green, blue).")
    return output(args, data, "\n".join(lines) + link_note(robot))


def cmd_calibration(args: argparse.Namespace) -> int:
    robot = connect(args)
    try:
        calibration = robot.calibration()
    finally:
        robot.close()
    data = {"ok": calibration is not None, "calibration": calibration.to_dict() if calibration else None}
    return output(args, data, calibration.describe() if calibration else f"No answer from {robot.port}.")


def camera_wait(pan: int, tilt: int, speed: int | None) -> float:
    """Seconds to stay connected: a move from the centre at this speed, plus the settle time."""
    if speed == 0:
        return 0.7
    dps = 100 if speed is None else speed
    return max(abs(pan - 90), abs(tilt - 90)) / dps + 0.7


# Named directions are positions measured from the centre, seen from behind the
# robot (#23). Each word moves one axis away from 90 by this sign.
CAMERA_CENTRE = 90
CAMERA_DEFAULT_DEGREES = 45
CAMERA_MAX_DEGREES = 90
# Pan: left is above 90, confirmed on the robot on 2026-11-20 (tests/robot/camera.py).
CAMERA_PAN_LEFT_SIGN = 1
# Tilt: up is below 90, confirmed on the robot on 2026-12-29 (#105).
CAMERA_TILT_UP_SIGN = -1
CAMERA_WORDS = {
    "left": ("pan", CAMERA_PAN_LEFT_SIGN),
    "right": ("pan", -CAMERA_PAN_LEFT_SIGN),
    "up": ("tilt", CAMERA_TILT_UP_SIGN),
    "down": ("tilt", -CAMERA_TILT_UP_SIGN),
}


def _is_number(text: str) -> bool:
    return text.lstrip("+-").isdigit()


def camera_target(words: list[str]) -> tuple[int, int, list[dict[str, Any]]]:
    """Pan and tilt for `conq camera`'s words, and the words as asked.

    Either PAN TILT as two angles, `centre`, or up to one pan word (left, right)
    and one tilt word (up, down), each with optional DEGREES from the centre.
    An axis not named goes to the centre. Raises ValueError for anything else.
    """
    words = [w.lower() for w in words]
    if words and _is_number(words[0]):
        if len(words) != 2 or not _is_number(words[1]):
            raise ValueError("give two angles, PAN TILT, such as: conq camera 90 90")
        pan, tilt = int(words[0]), int(words[1])
        for value in (pan, tilt):
            if not 0 <= value <= 180:
                raise ValueError("camera angles are 0 to 180 degrees")
        return pan, tilt, []
    if words == ["centre"]:
        return CAMERA_CENTRE, CAMERA_CENTRE, [{"word": "centre", "degrees": 0}]
    angles = {"pan": CAMERA_CENTRE, "tilt": CAMERA_CENTRE}
    asked: list[dict[str, Any]] = []
    named: dict[str, str] = {}
    i = 0
    while i < len(words):
        word = words[i]
        if word == "centre":
            raise ValueError("centre stands alone: conq camera centre")
        if word not in CAMERA_WORDS:
            raise ValueError(f"unknown camera word {word!r}: use centre, left, right, up or down, "
                             "or two angles PAN TILT")
        axis, sign = CAMERA_WORDS[word]
        if axis in named:
            raise ValueError(f"{named[axis]} and {word} both move the {axis}: give one {axis} word")
        named[axis] = word
        degrees = CAMERA_DEFAULT_DEGREES
        if i + 1 < len(words) and _is_number(words[i + 1]):
            degrees = int(words[i + 1])
            i += 1
            if not 0 <= degrees <= CAMERA_MAX_DEGREES:
                raise ValueError(f"{word} takes 0 to {CAMERA_MAX_DEGREES} degrees from the centre, "
                                 f"not {degrees}")
        angles[axis] = CAMERA_CENTRE + sign * degrees
        asked.append({"word": word, "degrees": degrees})
        i += 1
    if not asked:
        raise ValueError("say where to point the camera, such as: conq camera centre")
    return angles["pan"], angles["tilt"], asked


def camera_words(pan: int, tilt: int) -> str:
    """Where the camera points, in words and degrees from the centre, seen from behind the robot."""
    parts = []
    for axis, angle in (("pan", pan), ("tilt", tilt)):
        offset = angle - CAMERA_CENTRE
        if offset:
            word = next(w for w, (a, sign) in CAMERA_WORDS.items() if a == axis and sign * offset > 0)
            parts.append(f"{word} {abs(offset)}°")
    return ", ".join(parts) or "straight ahead"


def cmd_camera(args: argparse.Namespace) -> int:
    pan, tilt, asked = camera_target(args.where)
    message = protocol.camera_message(pan, tilt, args.speed)
    robot = connect(args)
    try:
        robot.send(message)
        time.sleep(camera_wait(pan, tilt, args.speed))  # the servos move, then settle
    finally:
        robot.close()
    return output(args, {"ok": True, "words": asked, "pan": pan, "tilt": tilt, "speed": args.speed},
                  f"Camera points {camera_words(pan, tilt)} (pan {pan}, tilt {tilt}).")


def cmd_ir(args: argparse.Namespace) -> int:
    from . import irkeys

    robot = connect(args)
    try:
        if args.action == "listen":
            since = robot.now()
            time.sleep(args.seconds)
            codes = [c for _, c in robot.ir_codes(since)]
            data = {"ok": True, "port": robot.port, "codes": [c.to_dict() for c in codes]}
            return output(args, data, "\n".join(c.describe() for c in codes) or "No IR codes received.")
        names = args.keys or (irkeys.REQUIRED + irkeys.OPTIONAL)
        say = lambda text: print(text, file=sys.stderr, flush=True)  # noqa: E731
        codes_by_key = irkeys.record_keys(robot, names, say)
    finally:
        robot.close()
    missing = [n for n in irkeys.REQUIRED if n in names and codes_by_key.get(n) is None]
    lines = irkeys.table_lines(codes_by_key)
    data = {"ok": not missing, "port": robot.port, "keys": codes_by_key, "missing": missing, "table": lines}
    text = ("Paste these into firmware/uno/devices/ir/src/ir_keys.cpp:\n" + "\n".join(lines)
            + (f"\nMissing: {', '.join(missing)}" if missing else ""))
    return output(args, data, text)


def cmd_stop(args: argparse.Namespace) -> int:
    robot = Robot(choose_port(args.port))
    robot.close()  # close() sends a stop
    return output(args, {"ok": True, "port": robot.port}, f"Stop sent on {robot.port}.")


def cmd_shell(args: argparse.Namespace) -> int:
    from .shell import Shell

    robot = connect(args)
    try:
        Shell(robot).cmdloop()
    except KeyboardInterrupt:
        pass
    finally:
        robot.close()
    return 0


def parse_answers(pairs: list[str]) -> dict[str, str]:
    answers = {}
    for pair in pairs:
        key, sep, value = pair.partition("=")
        if not sep:
            raise ValueError(f"--answer needs KEY=VALUE, got {pair}")
        answers[key.strip()] = value.strip()
    return answers


def cmd_test(args: argparse.Namespace) -> int:
    root = repo_root()
    paths = [Path(p) for p in args.tests] or robottest.find_tests(root / "tests" / "robot")
    tests = [robottest.load(p) for p in paths]

    if args.list:
        data = {"ok": True, "tests": [t.describe() for t in tests]}
        text = "\n".join(f"{t.name:<22} {'moves ' if t.moves else 'still '} {', '.join(t.requirements)}"
                         + ("  (USB only: checks power-on)" if t.needs_fresh_start else "")
                         for t in tests)
        return output(args, data, text)

    interactive = sys.stdin.isatty() and not args.json
    moving = [t.name for t in tests if t.moves]
    if moving and not args.confirm_moves and not interactive:
        return output(args, {"ok": False, "error": "tests that move the robot need --confirm-moves",
                             "moving_tests": moving},
                      "These tests move the robot: " + ", ".join(moving) + ". Add --confirm-moves.")

    port = choose_port(args.port)
    if network.is_network_port(port) or is_dongle(port):
        print("Over Wi-Fi: Upload-Cam switch on Cam, not Upload, and no cable to the robot. "
              "Tests that check power-on are skipped.", file=sys.stderr, flush=True)
    answers = parse_answers(args.answer)
    run_dir = Path(args.log_dir) if args.log_dir else (
        root / "build" / "robot-tests" / datetime.now().strftime("%Y%m%d-%H%M%S"))
    (run_dir / "logs").mkdir(parents=True, exist_ok=True)

    archived = False
    try:
        reports = []
        for test in tests:
            print(f"\n== {test.name} ({', '.join(test.requirements)})\nSetup: {test.setup}\n{test.brief}",
                  file=sys.stderr, flush=True)
            if interactive and (test.moves and not args.confirm_moves):
                input("Press Enter when ready, or Ctrl+C to stop. ")
            log_path = run_dir / "logs" / f"{test.name}.jsonl"
            report = robottest.run_test(test, port, log_path, answers, interactive)
            # The same layout as docs/test-reports/: report.json, and logs/ beside it.
            report["log"] = robottest.relative_path(log_path, run_dir)
            report["file"] = robottest.relative_path(test.path, root)
            reports.append(report)
            print(f"   -> {report['status']}", file=sys.stderr, flush=True)

        summary = {
            "ok": all(r["status"] == "passed" for r in reports),
            "status": ("passed" if all(r["status"] == "passed" for r in reports)
                       else "failed" if any(r["status"] == "failed" for r in reports) else "incomplete"),
            "conq": __version__,
            "reports": reports,
        }
        # The file holds no absolute paths (#89); the printed summary also says where it is.
        (run_dir / "report.json").write_text(json.dumps(summary, indent=2), encoding="utf-8")
        summary["folder"] = run_dir.as_posix()
        text = "\n".join(f"{r['test']:<22} {r['status']}" + (f"  ({r['results'][0]['detail']})"
                         if r["results"] and r["results"][0]["check"] == "fresh start" else "")
                         for r in reports) + f"\nReport: {run_dir / 'report.json'}"
        archive = archive_run(run_dir)
        archived = True
        summary["archive"] = archive.as_posix() if archive else None
        if archive:
            text += f"\nArchive: {archive}"
        return output(args, summary, text)
    finally:
        # Ctrl+C or an error: keep what the run wrote so far (#111).
        if not archived:
            archive_run(run_dir)


def printable(value: object) -> str:
    """Text from outside, such as a file name, with control characters escaped,
    so it can't change what the terminal shows."""
    return "".join(c if c.isprintable() else c.encode("unicode_escape").decode("ascii") for c in str(value))


def cmd_replay(args: argparse.Namespace) -> int:
    from . import replay

    if args.other and args.csv:
        raise ValueError("--csv takes one recording: export each run by itself")
    root = repo_root()
    try:
        source = (Path(args.recording) if args.recording
                  else replay.latest_run([*(root / "build" / "robot-tests").glob("*"),
                                          *(root / "build" / "live").glob("*")]))
        run = replay.load(source)
        name = run["run"]
        if args.other:
            run = replay.compare(run, replay.load(Path(args.other)))
            name = f"{name}-and-{run['other']}"
        out = Path(args.out) if args.out else root / "build" / "replay" / f"{name}.html"
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_text(replay.page(run), encoding="utf-8")
        tables = replay.write_csv(run, Path(args.csv)) if args.csv else []
    except (OSError, replay.ReplayError) as error:
        raise ValueError(f"could not make the replay: {printable(error)}") from error
    if not args.json and not args.no_open:
        webbrowser.open(out.resolve().as_uri())
    data = {"ok": True, "page": out.as_posix(), "csv": [p.as_posix() for p in tables],
            "recordings": [{key: item[key] for key in ("name", "duration", "messages", "skipped", "unknown")}
                           for item in run["recordings"]]}
    if args.other:
        data["compared_with"] = run["other"]
        data["only_in_one"] = run["only"]
        for shown, item in zip(data["recordings"], run["recordings"]):
            shown["other"] = {key: item["other"][key] for key in ("name", "duration", "messages", "skipped", "unknown")}
    left_out = [name for names in run.get("only", []) for name in names]
    text = "\n".join([f"{printable(r['name']):<22} {r['duration']:>7} s  {r['messages']} messages"
                      + (f", {r['skipped']} unreadable lines left out" if r["skipped"] else "")
                      for r in data["recordings"]]
                     + ([f"Only in one of the runs, so left out: {printable(', '.join(left_out))}"] if left_out else [])
                     + [f"Page: {printable(out)}"] + [f"CSV: {printable(p)}" for p in tables])
    return output(args, data, text)


def cmd_live(args: argparse.Namespace) -> int:
    from . import live

    if args.seconds is not None and args.seconds <= 0:
        raise ValueError("--seconds must be above 0")
    root = repo_root()
    robot: Robot | None = None
    log: Path | None = None
    full = False
    if args.follow is None:
        port = choose_port(args.port)  # fails before anything is written
        log = root / "build" / "live" / datetime.now().strftime("%Y%m%d-%H%M%S") / "logs" / "live.jsonl"
        log.parent.mkdir(parents=True, exist_ok=True)
        args.port = port
        try:
            robot = connect(args, log)
        except (PortError, ValueError):
            # Nothing came from the robot: leave no empty run for `conq replay` to find.
            if not log.is_file() or b'"rx"' not in log.read_bytes():
                log.unlink(missing_ok=True)
                log.parent.rmdir()
                log.parent.parent.rmdir()
            raise
        source = live.Feed(lambda: log)
    else:
        folder = Path(args.follow) if args.follow else root / "build" / "robot-tests"
        if args.follow and not folder.exists():
            raise ValueError(f"nothing to follow at {printable(folder)}")
        source = live.Feed(lambda: live.newest_log(folder))
    try:
        with live.Server(source) as server:
            print(f"Live view: {server.url}  (Ctrl+C ends it)", file=sys.stderr, flush=True)
            if not args.json and not args.no_open:
                webbrowser.open(server.url)
            end = time.monotonic() + args.seconds if args.seconds is not None else None
            try:
                while end is None or time.monotonic() < end:
                    if robot is not None and source.full:
                        full = True
                        break
                    time.sleep(0.1)
            except KeyboardInterrupt:
                pass
            messages = source.messages
    finally:
        if robot is not None:
            robot.close()  # sends a stop, as every command does
    data = {"ok": messages > 0, "messages": messages, "recording": log.as_posix() if log else None, "full": full,
            "link": robot.link_summary() if robot else None}
    text = f"{messages} messages." + ("\nIt ended because the recording was full. Start it again to go on." if full else "")
    text += (f"\nRecording: {printable(log)}\nReplay it with: conq replay" if log else "")
    return output(args, data, text + (link_note(robot) if robot else ""))


def archive_folder() -> str:
    """The folder that keeps every run: CONQ_ARCHIVE, else `archive` in
    conq.local.ini, where a relative path starts at the file's folder. Empty if
    neither is set."""
    value = os.environ.get("CONQ_ARCHIVE", "").strip()
    path = local_config()
    if value or not path.is_file():
        return value
    config = configparser.ConfigParser(interpolation=None)
    try:
        config.read_string(path.read_text(encoding="utf-8-sig"))
    except (OSError, UnicodeError, configparser.Error) as error:
        reason = " ".join(str(error).split())
        print(f"Warning: could not read {path.name} ({reason}).", file=sys.stderr, flush=True)
        return ""
    value = config.get("conq", "archive", fallback="").strip()
    return str(path.parent / Path(value).expanduser()) if value else ""


def archive_run(run_dir: Path) -> Path | None:
    """Copies the run to the archive folder (D8, #111). It never fails the run:
    a failed copy only warns, and with no folder set it only prints a hint."""
    archive = archive_folder()
    if not archive:
        print(f"Tip: set an archive folder outside the repo, in {local_config().name} or CONQ_ARCHIVE, "
              "to keep a copy of every run (docs/tools.md).", file=sys.stderr, flush=True)
        return None
    try:
        return robottest.archive_run(run_dir, archive)
    except OSError as error:
        print(f"Warning: could not copy the run to the archive folder ({error}). "
              f"It is still in {run_dir}.", file=sys.stderr, flush=True)
        return None


# --- Arguments --------------------------------------------------------------

CAMERA_HELP = """\
Directions are seen from behind the robot, looking where it looks. They are
positions measured from the centre, not steps from where the camera is now:
the robot doesn't report where the camera points.

  conq camera centre            straight ahead (pan 90, tilt 90)
  conq camera left              45 degrees left of centre; tilt goes to the centre
  conq camera right 30          30 degrees right of centre
  conq camera up 20             20 degrees up; pan goes to the centre
  conq camera left 30 up 20     one pan word and one tilt word together
  conq camera 120 70            precise angles: PAN TILT, each 0 to 180, 90 is the centre

DEGREES is 0 to 90 from the centre (default 45). An axis you don't name goes
to the centre. --speed works with every form."""

def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(prog="conq", description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--version", action="version", version=f"conq {__version__}")
    common = argparse.ArgumentParser(add_help=False)
    common.add_argument("--port", help="serial port, such as COM3 or /dev/ttyUSB0, "
                        "or the robot's network: tcp:192.168.4.1:100")
    common.add_argument("--json", action="store_true", help="print one JSON object")
    sub = parser.add_subparsers(dest="command", required=True)

    sub.add_parser("ports", parents=[common], help="list USB serial ports").set_defaults(func=cmd_ports)
    sub.add_parser("version", parents=[common], help="the firmware's version and commit").set_defaults(
        func=cmd_version)
    p = sub.add_parser("status", parents=[common], help="the robot's latest telemetry")
    p.add_argument("--seconds", type=float, default=1.2,
                   help="how long to listen (default 1.2, long enough for a health message)")
    p.set_defaults(func=cmd_status)
    p = sub.add_parser("drive", parents=[common], help="drive in one direction for a while, then stop")
    p.add_argument("direction", choices=list(protocol.DIRECTIONS), help="f b l r fl fr bl br")
    p.add_argument("speed", type=int, help="1 to 100 percent")
    p.add_argument("seconds", type=float, help="how long to drive")
    p.set_defaults(func=cmd_drive)
    p = sub.add_parser("turn", parents=[common],
                       help="turn on the spot by an angle with the gyro; positive is left (counterclockwise)")
    p.add_argument("degrees", type=int, help="-720 to 720, not 0")
    p.add_argument("--rate", type=int, default=90, metavar="DPS",
                   help="the fastest turn rate, 10 to 180 degrees a second (default 90)")
    p.set_defaults(func=cmd_turn)
    p = sub.add_parser("straight", parents=[common],
                       help="drive straight for a time, held straight by the gyro")
    p.add_argument("percent", type=int, help="-100 to 100, not 0; negative is backward")
    p.add_argument("seconds", type=float, help="0.1 to 10")
    p.set_defaults(func=cmd_straight)
    p = sub.add_parser("line", parents=[common],
                       help="calibrate over the line under the robot, then follow it for a time")
    p.add_argument("seconds", type=float, help="how long to run, with the 6 s or so that calibrating takes")
    p.add_argument("--speed", type=int, default=protocol.LINE_DEFAULT_SPEED, metavar="PERCENT",
                   help=f"15 to 60 (default {protocol.LINE_DEFAULT_SPEED})")
    p.set_defaults(func=cmd_line)
    p = sub.add_parser("avoid", parents=[common],
                       help="drive around for a time, turning away from obstacles")
    p.add_argument("seconds", type=float, help="how long, then it stops")
    p.add_argument("--speed", type=int, default=protocol.MODE_DEFAULT_SPEED, help="percent, 20 to 50 (default 40)")
    p.set_defaults(func=cmd_mode, mode=protocol.MODE_AVOID)
    p = sub.add_parser("follow", parents=[common],
                       help="keep about 20 cm from the object ahead, for a time")
    p.add_argument("seconds", type=float, help="how long, then it stops")
    p.add_argument("--speed", type=int, default=protocol.MODE_DEFAULT_SPEED,
                   help="the fastest, in percent, 20 to 50 (default 40)")
    p.set_defaults(func=cmd_mode, mode=protocol.MODE_FOLLOW)
    sub.add_parser("scan", parents=[common],
                   help="turn once on the spot and draw what is around the robot").set_defaults(func=cmd_scan)
    sub.add_parser("check", parents=[common],
                   help="the robot tests its own parts; it turns a little each way").set_defaults(func=cmd_check)
    sub.add_parser("calibration", parents=[common],
                   help="the line sensors' stored calibration and their readings now").set_defaults(func=cmd_calibration)
    p = sub.add_parser("ir", parents=[common], help="the IR remote: record its key codes, or listen")
    p.add_argument("action", choices=["record", "listen"])
    p.add_argument("--keys", nargs="*", help="keys to record (default: up down left right ok 1 to 6)")
    p.add_argument("--seconds", type=float, default=10.0, help="how long to listen (default 10)")
    p.set_defaults(func=cmd_ir)
    sub.add_parser("stop", parents=[common], help="brake both tracks").set_defaults(func=cmd_stop)
    p = sub.add_parser(
        "camera", parents=[common], help="point the camera: centre, left, right, up, down, or PAN TILT",
        formatter_class=argparse.RawDescriptionHelpFormatter,
        description="Point the camera on its pan-tilt mount.\n"
                    "Pan turns the camera left and right; tilt nods it up and down.",
        epilog=CAMERA_HELP)
    p.add_argument("where", nargs="+", metavar="WHERE",
                   help="centre; or left|right and up|down, each with optional DEGREES; or PAN TILT")
    p.add_argument("--speed", type=int, metavar="DPS",
                   help="degrees a second, 0 to 999; 0 is as fast as possible (default 100)")
    p.set_defaults(func=cmd_camera)
    sub.add_parser("shell", parents=[common], help="interactive prompt, for people").set_defaults(func=cmd_shell)
    p = sub.add_parser("test", parents=[common], help="run robot tests from tests/robot/")
    p.add_argument("tests", nargs="*", help="test files; all of tests/robot/ if none")
    p.add_argument("--list", action="store_true", help="list the tests without running them")
    p.add_argument("--answer", action="append", default=[], metavar="KEY=VALUE",
                   help="answer a test's question in advance, such as tracks_correct=yes")
    p.add_argument("--confirm-moves", action="store_true",
                   help="confirm the tracks are clear for tests that move the robot")
    p.add_argument("--log-dir", help="where to write logs and the report (default build/robot-tests/<time>)")
    p.set_defaults(func=cmd_test)
    p = sub.add_parser("live", parents=[common], help="watch the robot's telemetry live in the browser",
                       description="Shows the robot's telemetry as it arrives, on the same page as `conq replay`, "
                                   "and records it in build/live/. It sends the robot no command except a stop "
                                   "when it ends. Only this computer can open the page.")
    p.add_argument("--follow", nargs="?", const="", metavar="PATH",
                   help="don't connect to the robot: show a recording that another conq is writing, a .jsonl log or "
                        "a folder's newest one (default: the test runs in build/robot-tests/)")
    p.add_argument("--seconds", type=float, help="end after this long (default: Ctrl+C ends it)")
    p.add_argument("--no-open", action="store_true", help="print the page's address without opening it")
    p.set_defaults(func=cmd_live)
    p = sub.add_parser("replay", help="replay a recording in the browser, with every signal on one timeline",
                       description="Makes one web page from a recording and opens it. It needs no robot, "
                                   "internet or server.")
    p.add_argument("recording", nargs="?",
                   help="a .jsonl log, or a run folder that `conq test` wrote (default: the latest run)")
    p.add_argument("other", nargs="?",
                   help="a second one, to compare with the first on the same charts")
    p.add_argument("--out", metavar="FILE", help="where to write the page (default build/replay/<run>.html)")
    p.add_argument("--csv", metavar="FOLDER", help="also write the signals as CSV files, for other tools")
    p.add_argument("--no-open", action="store_true", help="write the page without opening it")
    p.add_argument("--json", action="store_true", help="print one JSON object, and don't open the page")
    p.set_defaults(func=cmd_replay)
    return parser


def main(argv: list[str] | None = None) -> int:
    args = build_parser().parse_args(argv)
    try:
        return int(args.func(args))
    except (PortError, ValueError, robottest.TestDefinitionError) as error:
        if getattr(args, "json", False):
            print(json.dumps({"ok": False, "error": str(error)}, indent=2))
        else:
            print(f"conq: {error}", file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
