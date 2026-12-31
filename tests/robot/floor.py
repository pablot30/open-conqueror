"""No floor: the robot stops when it is lifted and at a table's edge, and then only backs away."""

REQUIREMENTS = ["S8", "S1"]
MOVES = True
SETUP = """Battery charged. Run line tracking once first, so the line sensors are
calibrated. No USB cable for part 2: connect over the robot's own Wi-Fi
(--port tcp:192.168.4.1), Upload-Cam switch on Cam. A table with no dark
patches and something soft on the floor below its edge."""
BRIEF = """Two parts, about 2 minutes.

1. Lifted: hold the robot in the air, away from everything. The tracks turn
   backward for 1 second, and must not turn forward or on the spot.
2. Edge: put it on the table about 30 cm from the edge, facing it squarely.
   It drives forward at 30%, then at 40% and at 50%, for up to 4 seconds each, and must
   stop by itself at the edge. Keep a hand ready in front of it.

Skip part 2 with --answer edge=no."""

NO_FLOOR = 0x08
EDGE_SPEEDS = (30, 40, 50)
EDGE_S = 4.0


def ask(t, key, question):
    answer = t.answers.get(key)
    if answer is None and t.interactive:
        answer = input(f"{question} [y/n] ").strip()
    return None if answer is None else answer.lower() in ("y", "yes", "true", "1")


def skip(t, name, answer):
    detail = "answered no" if answer is False else "not asked: nobody answered"
    t.results.append({"check": name, "status": "skipped", "requirements": ["S8"], "detail": detail})
    t.say(f"  SKIP {name}: {detail}")


def readings(t, when):
    calibration = t.robot.calibration()
    if calibration is not None:
        t.say(f"  line sensors {when}: {calibration.now}, calibrated: {calibration.stored}")


def drive(robot, left, right, seconds):
    """Resends a drive command, and returns the telemetry from after it settled."""
    from conq.protocol import NEUTRAL, STOP, drive_message

    robot.send(NEUTRAL)
    since = robot.now()
    robot.stream(drive_message(left, right), seconds)
    samples = [s for _, s in robot.telemetry(since + 0.25)]
    robot.send(STOP)
    return samples


def lifted(t):
    answer = ask(t, "lifted", "Part 1: hold the robot in the air. Ready?")
    if not answer:
        skip(t, "lifted", answer)
        return
    readings(t, "lifted")
    for name, left, right in (("forward", 40, 40), ("a turn", -40, 40)):
        t.step(f"lifted: {name}")
        samples = drive(t.robot, left, right, 1.0)
        t.check(f"lifted: {name} doesn't move the tracks",
                bool(samples) and all(s.left_pwm == 0 and s.right_pwm == 0 for s in samples), "", ["S8", "S1"])
        t.check(f"lifted: {name} reports no floor", bool(samples) and all(s.faults & NO_FLOOR for s in samples),
                "", ["S8"])
    t.step("lifted: backward")
    samples = drive(t.robot, -40, -40, 1.0)
    t.check("lifted: backward works", bool(samples) and all(s.left_pwm < 0 and s.right_pwm < 0 for s in samples),
            "", ["S8"])


def edge(t):
    for speed in EDGE_SPEEDS:
        key = f"edge{speed}" if "edge" not in t.answers else "edge"
        answer = ask(t, key, f"Part 2: robot on the table, 30 cm from the edge, facing it. Drive at {speed}%?")
        if not answer:
            skip(t, f"stops at the edge at {speed}%", answer)
            continue
        readings(t, "on the table")
        t.step(f"towards the edge at {speed}%")
        samples = drive(t.robot, speed, speed, EDGE_S)
        readings(t, "at the edge")
        moved = any(s.left_pwm > 0 for s in samples)
        t.check(f"stops at the edge at {speed}%",
                moved and bool(samples) and samples[-1].left_pwm == 0 and bool(samples[-1].faults & NO_FLOOR),
                "" if moved else "it never drove", ["S8"])
        t.confirm(f"stayed{speed}", "Did it stay on the table without your hand?", ["S8"])


def run(t):
    lifted(t)
    edge(t)
