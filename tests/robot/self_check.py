"""Self-check: passes on a healthy robot, names an unplugged sensor and a held track, doesn't drive when lifted, and starts from the IR remote."""

REQUIREMENTS = ["F20", "F10", "S1", "S3", "S7", "S8"]
MOVES = True
SETUP = """Battery charged. Robot on a light, hard floor or a table, 30 cm clear all
round, facing something hard (not cloth) within 2 m. Over Wi-Fi (--port
tcp:192.168.4.1, Upload-Cam switch on Cam) or over USB with a loose cable."""
BRIEF = """Each run takes about 10 s: the camera points to both sides, up and down, then
each track turns the robot a little and back. MODE stops it. Each run is skipped
with --answer <name>=no: healthy, held, lifted, quiet, remote, unplugged."""

QUIET_STOP_S = 0.8  # S3's 0.3 s, plus the Wi-Fi's delays
REMOTE_WAIT_S = 180.0
QUIET_AFTER_S = 5.6  # the left track has power by then, seen on 2026-12-31
CAMERA = 3  # CheckPhase in firmware/uno/modes/selfcheck/
LINE_SENSORS = ("left line sensor", "middle line sensor", "right line sensor")
TRACKS = ("left track", "right track")


def ask(t, key, question):
    answer = t.answers.get(key)
    if answer is None and t.interactive:
        answer = input(f"{question} [y/n] ").strip()
    return None if answer is None else answer.lower() in ("y", "yes", "true", "1")


def wanted(t, key, question, requirements):
    answer = ask(t, key, question)
    if not answer:
        detail = "answered no" if answer is False else "not asked: nobody answered"
        t.results.append({"check": key, "status": "skipped", "requirements": requirements, "detail": detail})
        t.say(f"  SKIP {key}: {detail}")
    return bool(answer)


def go(t, name):
    t.step(f"{name}: the self-check")
    result, report = t.robot.self_check()
    parts = report.parts if report else {}
    t.say(f"  ended: {result.result_name if result else 'no answer'}")
    for part, state in parts.items():
        t.say(f"    {state:<10}  {part}")
    if report:
        t.say(f"    power: left {report.left_percent}%, right {report.right_percent}%")
    return parts


def summary(parts):
    return ", ".join(f"{part} {state}" for part, state in parts.items() if state != "passed") or "all passed"


def run(t):
    robot = t.robot
    if not robot.wait_for(lambda: [s for _, s in robot.sensors() if s.gyro_status == 0], 6.0):
        t.check("gyro valid", False, "no valid gyro reading", ["F20"])
        return

    if wanted(t, "healthy", "Healthy: robot on the floor, nothing touching it. Ready?", ["F20"]):
        parts = go(t, "healthy")
        t.check("healthy: every part passes", bool(parts) and set(parts.values()) == {"passed"},
                summary(parts) if parts else "no report", ["F20"])
        t.confirm("camera", "Did the camera move to both sides, up and down, and back to the centre?", ["F20"])
        t.confirm("led", "Did the LED show red, green and blue, then eight green flashes?", ["F20"])

    if wanted(t, "held", "Held: leave it alone until the camera moves, then hold it firmly in place by its "
                         "body, fingers off the tracks, until it ends. Ready?", ["F20", "S7"]):
        parts = go(t, "held")
        t.check("held: both tracks fail", bool(parts) and all(parts[p] == "failed" for p in TRACKS),
                summary(parts) if parts else "no report", ["F20", "S7"])

    if wanted(t, "lifted", "Lifted: hold it still in the air, nothing below its front. Ready?", ["F20", "S8"]):
        since = robot.now()
        parts = go(t, "lifted")
        still = all(s.left_pwm == 0 and s.right_pwm == 0 for _, s in robot.telemetry(since))
        t.check("lifted: the tracks don't move and aren't tested",
                bool(parts) and still and all(parts[p] == "not tested" for p in TRACKS),
                summary(parts) if parts else "no report", ["F20", "S8"])
        t.check("lifted: no line sensor counts as unplugged",
                bool(parts) and all(parts[p] == "not tested" for p in LINE_SENSORS), summary(parts), ["F20"])

    if wanted(t, "quiet", "Quiet: robot on the floor again. The computer goes quiet halfway. Ready?", ["S3"]):
        from conq.protocol import MODE_CHECK

        t.step(f"quiet: {QUIET_AFTER_S:.1f} s of the self-check, then silence")
        since = robot.now()
        robot.run_mode(MODE_CHECK, 40, QUIET_AFTER_S, stop=False)
        at = robot.now()
        ended = robot.wait_for(lambda: robot.mode_results(at - 0.1), 3.0)
        took = ended[0][0] - at if ended else None
        t.check("a track had power when the computer went quiet",
                any(s.left_pwm != 0 or s.right_pwm != 0 for _, s in robot.telemetry(since)), "", ["S3"])
        t.check("stops when the computer goes quiet", took is not None and took <= QUIET_STOP_S,
                f"{took:.2f} s" if took is not None else "no end reported", ["S3"])
        if not ended:
            robot.send(b"{S}")

    if wanted(t, "remote", "Remote: robot on the floor, remote in your hand. Ready?", ["F10", "S1"]):
        since = robot.now()
        t.say("Press 4 on the remote, then the MODE button once the camera moves.")
        started = robot.wait_for(lambda: [s for _, s in robot.mode_samples(since) if s.phase == CAMERA], REMOTE_WAIT_S)
        t.check("key 4 starts it", bool(started), "", ["F10"])
        if started:
            ended = robot.wait_for(lambda: robot.mode_results(since), REMOTE_WAIT_S)
            t.check("MODE stops it", bool(ended) and ended[0][1].result_name == "stopped", "", ["S1"])

    if wanted(t, "unplugged", "Unplugged: switch the robot off, unplug the line sensors (at header P7 or at the "
                              "sensors' own end), switch it on "
                              "and put it on the floor. Ready?", ["F20"]):
        robot.wait_for(lambda: robot.telemetry(robot.now() - 0.5), 30.0)
        t.wait(3.0)  # the gyro calibrates
        parts = go(t, "unplugged")
        t.check("unplugged: all three line sensors fail",
                bool(parts) and all(parts[p] == "failed" for p in LINE_SENSORS),
                summary(parts) if parts else "no report", ["F20"])
        t.say("Switch the robot off and plug the line sensors in again.")
