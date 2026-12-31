"""Obstacle avoidance: turns away from a box, a corner and a dead end, stops when held back, and starts from the IR remote."""

REQUIREMENTS = ["F7", "F10", "S1", "S3", "S7"]
MOVES = True
SETUP = """No USB cable: connect over the robot's own Wi-Fi (--port
tcp:192.168.4.1), Upload-Cam switch on Cam. Battery charged. Open, hard floor,
at least 2 x 2 m. A cardboard box at least 20 cm wide and taller than the
robot, and boards or books for a corner and a dead end about 50 cm wide."""
BRIEF = """The robot drives at about 15 cm/s, stops about 15 cm from an obstacle,
turns 90 degrees left, then 180 degrees right, and drives on. MODE stops it at
any time. About 6 minutes, in runs of up to 25 s. Each run is skipped with
--answer <name>=no: box, corner, deadend, slanted, cushion, held, remote."""

SPEED = 40
QUIET_STOP_S = 0.8  # S3's 0.3 s, plus the Wi-Fi's delays
REMOTE_WAIT_S = 60.0
DRIVING, LOOK_LEFT, LOOK_RIGHT = 2, 4, 6  # AvoidPhase in firmware/uno/modes/avoid/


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


def go(t, name, seconds, stop=True):
    from conq.protocol import MODE_AVOID

    t.step(f"{name}: {seconds:.0f} s at {SPEED}%")
    since = t.robot.now()
    result = t.robot.run_mode(MODE_AVOID, SPEED, seconds, stop=stop)
    samples = [s for _, s in t.robot.mode_samples(since)]
    for phase, side in ((LOOK_LEFT, "left"), (LOOK_RIGHT, "right")):
        seen = [s.filtered_mm for s in samples if s.phase == phase and s.filtered_mm]
        if seen:
            t.say(f"  first look {side}: {seen[0] / 10:.0f} cm")
    # The filter hides these from the robot, but they say how good the sensor is.
    odd = sum(1 for s in samples if s.phase == DRIVING and s.filtered_mm and abs(s.distance_mm - s.filtered_mm) > 200)
    t.say(f"  ended: {result.result_name if result else 'ran its time'}; pings far from the median: {odd}")
    return result, samples


def obstacle(t, key, question, seconds=20.0):
    if not wanted(t, key, question, ["F7"]):
        return
    result, samples = go(t, key, seconds)
    phases = {s.phase for s in samples}
    looked = next((i for i, s in enumerate(samples) if s.phase == LOOK_RIGHT), len(samples))
    t.check(f"{key}: looked both ways", {LOOK_LEFT, LOOK_RIGHT} <= phases, "", ["F7"])
    t.check(f"{key}: drove on afterwards", result is None and any(s.phase == DRIVING for s in samples[looked:]),
            result.result_name if result else "", ["F7"])
    t.confirm(f"{key}-way", "Did it choose a sensible way out?", ["F7"])
    t.confirm(f"{key}-clear", "Did it get out without touching anything, or with no more than a light touch while turning?", ["F7"])


def held(t):
    if not wanted(t, "held", "Held back: robot 80 cm from the box, facing it. When it drives, hold it back by "
                             "its body so that it stays in place. Ready?", ["S7"]):
        return
    result, _ = go(t, "held", 10.0)
    t.check("held: reported stuck", result is not None and result.result_name == "stuck",
            result.result_name if result else "still running", ["S7"])


def remote(t):
    if not wanted(t, "remote", "Remote: robot on open floor, remote in your hand. Ready?", ["F10", "S1"]):
        return
    robot = t.robot
    for how in ("OK", "the MODE button"):
        since = robot.now()
        t.say("Press 2 on the remote now.")
        started = robot.wait_for(lambda: [s for _, s in robot.mode_samples(since) if s.phase == DRIVING],
                                 REMOTE_WAIT_S)
        if not t.check(f"key 2 starts it, before {how}", bool(started), "", ["F10"]):
            return
        t.say(f"Now press {how} to stop it.")
        ended = robot.wait_for(lambda: robot.mode_results(since), REMOTE_WAIT_S)
        t.check(f"{how} stops it", bool(ended) and ended[0][1].result_name == "stopped", "", ["S1"])
        t.wait(1.0)


def quiet(t):
    result, _ = go(t, "computer goes quiet", 3.0, stop=False)
    at = t.robot.now()
    if not t.check("still running when the computer goes quiet", result is None, "", ["S3"]):
        return
    ended = t.robot.wait_for(lambda: t.robot.mode_results(at - 0.1), 3.0)
    took = ended[0][0] - at if ended else None
    t.check("stops when the computer goes quiet", took is not None and took <= QUIET_STOP_S,
            f"{took:.2f} s" if took is not None else "no end reported", ["S3"])
    if not ended:
        t.robot.send(b"{S}")


def run(t):
    if not t.robot.wait_for(lambda: [s for _, s in t.robot.sensors() if s.gyro_status == 0], 6.0):
        t.check("gyro valid", False, "no valid gyro reading", ["F7"])
        return
    if wanted(t, "box", "Box: robot on open floor, 80 cm from the box, facing it. It runs twice: the first time "
                        "for 3 s only, to check that it stops when the computer goes quiet. Ready?", ["F7", "S3"]):
        quiet(t)
        t.answers.setdefault("boxagain", "yes")
        obstacle(t, "boxagain", "")
    obstacle(t, "corner", "Corner: two boards at a right angle, robot 60 cm from one of them and beside the other. Ready?")
    obstacle(t, "deadend", "Dead end: three boards around the robot, about 50 cm wide, open behind it. Ready?")
    if wanted(t, "slanted", "Angled board: standing upright, not leaning, and turned about 45 degrees to the "
                            "robot's path, 80 cm away. It may not see it, so keep a hand ready. Ready?", ["F7"]):
        go(t, "slanted", 10.0)
    if wanted(t, "cushion", "Cushion 80 cm away: it may not see it, so keep a hand ready. Ready?", ["F7"]):
        go(t, "cushion", 10.0)
    held(t)
    remote(t)
