"""Follow: keeps its distance from a box that is led away, stops with it, waits when it comes closer, searches when it is gone, and starts from the IR remote."""

REQUIREMENTS = ["F8", "F10", "S1", "S3"]
MOVES = True
SETUP = """No USB cable: connect over the robot's own Wi-Fi (--port
tcp:192.168.4.1), Upload-Cam switch on Cam. Battery charged. Open, hard floor,
at least 2 x 2 m, with walls and furniture more than 80 cm from the robot. A
cardboard box at least 20 cm wide and taller than the robot."""
BRIEF = """The robot drives at up to 15 cm/s and keeps about 20 cm from the box. MODE
stops it at any time. About 5 minutes, in runs of up to 20 s. Each run is
skipped with --answer <name>=no: still, lead, closer, gone, sideways, remote."""

SPEED = 40
QUIET_STOP_S = 0.8  # S3's 0.3 s, plus the Wi-Fi's delays
REMOTE_WAIT_S = 60.0
FOLLOWING, LEFT, RIGHT = 2, 3, 4  # FollowPhase in firmware/uno/modes/follow/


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
    from conq.protocol import MODE_FOLLOW

    t.step(f"{name}: {seconds:.0f} s at up to {SPEED}%")
    since = t.robot.now()
    result = t.robot.run_mode(MODE_FOLLOW, SPEED, seconds, stop=stop)
    samples = [s for _, s in t.robot.mode_samples(since)]
    t.say(f"  ended: {result.result_name if result else 'ran its time'}")
    return result, samples


def distances(samples):
    return [s.filtered_mm / 10 for s in samples if s.phase == FOLLOWING and s.filtered_mm]


def run(t):
    robot = t.robot
    if not robot.wait_for(lambda: [s for _, s in robot.sensors() if s.gyro_status == 0], 6.0):
        t.check("gyro valid", False, "no valid gyro reading", ["F8"])
        return

    if wanted(t, "still", "Still: robot 50 cm from the box, facing it. Leave the box where it is. Ready?", ["F8", "S3"]):
        result, samples = go(t, "still", 8.0, stop=False)
        at = robot.now()
        seen = distances(samples)
        t.check("still: ends 16 to 25 cm away", result is None and bool(seen) and 16 <= seen[-1] <= 25,
                f"{seen[-1]:.1f} cm, nearest {min(seen):.1f} cm" if seen else "no distance", ["F8"])
        ended = robot.wait_for(lambda: robot.mode_results(at - 0.1), 3.0)
        took = ended[0][0] - at if ended else None
        t.check("stops when the computer goes quiet", took is not None and took <= QUIET_STOP_S,
                f"{took:.2f} s" if took is not None else "no end reported", ["S3"])
        if not ended:
            robot.send(b"{S}")

    if wanted(t, "lead", "Lead: robot 25 cm from the box. When it starts, move the box away slowly for about 1 m, "
                         "then stop it suddenly. Ready?", ["F8"]):
        result, samples = go(t, "lead", 20.0)
        seen = distances(samples)
        t.check("lead: followed to the end", result is None and bool(seen) and 16 <= seen[-1] <= 25,
                f"nearest {min(seen):.1f} cm, furthest {max(seen):.1f} cm" if seen else "no distance", ["F8"])
        t.confirm("smooth", "Did it slow down smoothly, without touching the box?", ["F8"])

    if wanted(t, "closer", "Closer: robot 25 cm from the box. When it stands still, push the box to about 10 cm "
                           "from it. Ready?", ["F8"]):
        since = robot.now()
        result, _ = go(t, "closer", 10.0)
        t.check("closer: waits, and never backs away",
                result is None and all(s.left_pwm >= 0 and s.right_pwm >= 0 for _, s in robot.telemetry(since)),
                "", ["F8"])

    if wanted(t, "gone", "Gone: robot 25 cm from the box. When it stands still, take the box away. Ready?", ["F8"]):
        result, samples = go(t, "gone", 25.0)
        phases = {s.phase for s in samples}
        t.check("gone: searches both ways, then stops",
                result is not None and result.result_name.startswith("lost") and {LEFT, RIGHT} <= phases,
                result.result_name if result else "still running", ["F8"])

    if wanted(t, "sideways", "Sideways: robot 25 cm from the box. When it stands still, move the box to its left, "
                             "about 40 cm away. Ready?", ["F8"]):
        result, samples = go(t, "sideways", 20.0)
        seen = distances(samples)
        t.check("sideways: finds it again", result is None and bool(seen) and seen[-1] <= 25,
                result.result_name if result else "", ["F8"])
        t.confirm("facing", "Does the robot face the box well enough?", ["F8"])

    if wanted(t, "remote", "Remote: robot 50 cm from the box, remote in your hand. Ready?", ["F10", "S1"]):
        for how in ("OK", "the MODE button"):
            since = robot.now()
            t.say("Press 3 on the remote now.")
            started = robot.wait_for(lambda: [s for _, s in robot.mode_samples(since) if s.phase == FOLLOWING],
                                     REMOTE_WAIT_S)
            if not t.check(f"key 3 starts it, before {how}", bool(started), "", ["F10"]):
                return
            t.say(f"Now press {how} to stop it.")
            ended = robot.wait_for(lambda: robot.mode_results(since), REMOTE_WAIT_S)
            t.check(f"{how} stops it", bool(ended) and ended[0][1].result_name == "stopped", "", ["S1"])
            t.wait(1.0)
