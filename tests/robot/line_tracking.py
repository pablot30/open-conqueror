"""Line tracking: the robot calibrates over the line, follows it for laps, stops when the computer goes quiet, searches both ways when the line is gone, and starts from the IR remote."""

REQUIREMENTS = ["F6", "F10", "T5", "S1", "S2", "S3"]
MOVES = True
SETUP = """No USB cable: flash the robot first, then set the Upload-Cam switch to
Cam and connect over the robot's own Wi-Fi (--port tcp:192.168.4.1), after
the steps in docs/tools.md, "Joining the robot's network". Battery charged.
The ELEGOO mat, or a loop of dark tape about 2 cm wide, flat on a hard floor
with its edges taped down. Put the robot on a straight part of the line,
facing along it, with the middle sensor over the line. Have a blank sheet of
A4 paper or larger, the colour of the floor, for part 2."""
BRIEF = """The tracks move, in three parts, about 5 minutes in all. MODE stops it at any time.

1. It stands still for 1 second, turns about 60 degrees left, then 60 degrees
   right of where it started, comes back to the line and follows it for a
   minute, about 10 cm a second. Watch whether it stays on the line. Then the
   computer goes quiet on purpose, and the robot must stop by itself.
2. Lost line: it asks you to lay the blank sheet across the line, at least 30
   cm in front of the robot. The robot follows the line onto the sheet, turns
   up to 100 degrees each way to look for it, and must stop.
3. Remote: press 1 to start line tracking and OK to stop it. Then the same
   again, with the MODE button as the stop. These runs need no computer, but
   if a connected one drops off the Wi-Fi, the camera board stops the robot.

Skip parts 2 and 3 with --answer sheet=no and --answer remote=no. For T5,
run `conq calibration`, switch the robot off and on, and run it again."""

SPEED = 35
FOLLOW_S = 66.0          # with the 6 s that calibrating takes
LAPS = 1.0
FOLLOWING_SHARE = 0.95   # of the messages once it first reached the line
QUIET_STOP_S = 0.8       # S3's 0.3 s, plus the Wi-Fi's delays
LOST_S = 60.0
REMOTE_WAIT_S = 60.0
FOLLOWING = 5            # LinePhase in firmware/uno/modes/linefollow/
SEARCHING = (6, 7)


def ask(t, key, question):
    """A yes/no answer that steers the test. None if nobody answered."""
    answer = t.answers.get(key)
    if answer is None and t.interactive:
        answer = input(f"{question} [y/n] ").strip()
    return None if answer is None else answer.lower() in ("y", "yes", "true", "1")


def skip(t, name, requirements, answer):
    detail = "answered no" if answer is False else "not asked: nobody answered"
    t.results.append({"check": name, "status": "skipped", "requirements": requirements, "detail": detail})
    t.say(f"  SKIP {name}: {detail}")


def degrees_turned(robot, since):
    """The heading's change, added up from one sensor message to the next."""
    headings = [s.heading_cdeg for _, s in robot.sensors(since) if s.gyro_status in (0, 2)]
    return sum((b - a + 18000) % 36000 - 18000 for a, b in zip(headings, headings[1:])) / 100


def follow(t):
    robot = t.robot
    t.step(f"follow the line at {SPEED}% for {FOLLOW_S:.0f} s")
    since = robot.now()
    result = robot.follow_line(SPEED, FOLLOW_S, stop=False)
    quiet_at = robot.now()
    t.check("ran for the whole time", result is None, result.result_name if result else "", ["F6"])
    samples = [s for at, s in robot.line_samples(since)]
    first = next((i for i, s in enumerate(samples) if s.phase == FOLLOWING), None)
    if not t.check("calibrated and reached the line", first is not None,
                   f"phases seen: {sorted({s.phase_name for s in samples})}", ["F6"]):
        robot.send(b"{S}")
        return
    after = samples[first:]
    share = sum(1 for s in after if s.phase == FOLLOWING) / len(after)
    t.check("stayed on the line", share >= FOLLOWING_SHARE, f"following in {share:.0%} of messages", ["F6"])
    positions = [abs(s.position_mm) for s in after if s.phase == FOLLOWING and s.position_mm is not None]
    turned = degrees_turned(robot, since)
    t.check(f"at least {LAPS:.0f} lap", abs(turned) >= LAPS * 360 - 20, f"turned {turned:+.0f} degrees", ["F6"])
    if positions:
        t.say(f"  position: average {sum(positions) / len(positions):.1f} mm off, worst {max(positions):.1f} mm")
    if result is not None:
        return
    t.step("the computer goes quiet")
    ended = robot.wait_for(lambda: robot.line_results(quiet_at - 0.1), 3.0)
    took = ended[0][0] - quiet_at if ended else None
    t.check("stops when the computer goes quiet", took is not None and took <= QUIET_STOP_S,
            f"{took:.2f} s after the last message" if took is not None else "no end reported", ["S3"])
    if not ended:
        robot.send(b"{S}")
    t.wait(1.0)


def stored(t):
    calibration = t.robot.calibration()
    if t.check("calibration stored", calibration is not None and calibration.stored, "", ["T5"]):
        t.say("  " + calibration.describe().replace("\n", "\n  "))


def lost(t):
    wanted = ask(t, "sheet", "Part 2: put the robot back on a straight part, facing along the line, and lay the "
                             "blank sheet across the line at least 30 cm in front of it. Ready?")
    if not wanted:
        skip(t, "searches both ways, then stops", ["F6"], wanted)
        return
    robot = t.robot
    t.step("follow the line onto the sheet")
    since = robot.now()
    result = robot.follow_line(SPEED, LOST_S)
    phases = {s.phase for _, s in robot.line_samples(since)}
    t.check("searches both ways, then stops",
            result is not None and result.result_name == "line lost" and set(SEARCHING) <= phases,
            result.result_name if result else "still running after its time", ["F6"])


def one_remote_run(t, how, requirement):
    """Key 1 starts it; OK or MODE stops it."""
    robot = t.robot
    t.step(f"key 1 starts, {how} stops")
    since = robot.now()
    t.say("Press 1 on the remote now.")
    started = robot.wait_for(lambda: [s for _, s in robot.line_samples(since) if s.phase == FOLLOWING], REMOTE_WAIT_S)
    if not t.check(f"key 1 starts line tracking, before {how}", bool(started), "", ["F10"]):
        return
    t.say(f"Now press {how} to stop it.")
    ended = robot.wait_for(lambda: robot.line_results(since), REMOTE_WAIT_S)
    t.check(f"{how} stops it", bool(ended) and ended[0][1].result_name == "stopped",
            ended[0][1].result_name if ended else "no end reported", [requirement])
    t.wait(1.0)
    after = [s for _, s in robot.telemetry(robot.now() - 0.5)]
    t.check(f"it stays stopped after {how}", bool(after) and all(s.left_pwm == 0 and s.right_pwm == 0 for s in after),
            "", ["S1"])


def remote(t):
    wanted = ask(t, "remote", "Part 3: take the sheet away, put the robot on a straight part and take the remote. Ready?")
    if not wanted:
        skip(t, "the remote starts line tracking", ["F10", "S1", "S2"], wanted)
        return
    one_remote_run(t, "OK", "S2")
    again = ask(t, "mode", "Put the robot back on a straight part, for the same with the MODE button as the stop. Ready?")
    if not again:
        skip(t, "MODE stops line tracking", ["S1"], again)
        return
    one_remote_run(t, "MODE", "S1")


def run(t):
    if not t.robot.wait_for(lambda: [s for _, s in t.robot.sensors() if s.gyro_status == 0], 6.0):
        t.check("gyro valid", False, "no valid gyro reading", ["F6"])
        return
    follow(t)
    stored(t)
    lost(t)
    remote(t)
