"""Scan: turns once, finds three boxes at measured places, and stops on MODE and when the computer goes quiet."""

REQUIREMENTS = ["F21", "S1", "S3"]
MOVES = True
SETUP = """No USB cable: connect over the robot's own Wi-Fi (--port
tcp:192.168.4.1), Upload-Cam switch on Cam. Battery charged. Open, hard floor,
walls and furniture more than 1.7 m from the robot. Three boxes at least 20 cm
wide and taller than the robot, their flat side towards it: 60 cm to its left,
90 cm behind it and 120 cm to its right, measured from the robot's middle."""
BRIEF = """The robot turns on the spot to the left, once, in about 12 s, with a short
pause halfway. MODE stops it. Each run is skipped with --answer <name>=no: boxes,
quiet, mode."""

BOXES = {"left": (90, 600), "behind": (180, 900), "right": (270, 1200)}  # degrees, mm
ANGLE_DEG = 15  # the beam is about 30 degrees wide
DISTANCE_MM = 50  # placing the boxes by hand, and T3's 2 cm
QUIET_STOP_S = 0.8  # S3's 0.3 s, plus the Wi-Fi's delays
STOP_WAIT_S = 30.0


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


def boxes(t):
    from conq import scan

    result, found = t.robot.scan()
    t.say(scan.draw(found))
    t.check("turns all the way round", result is not None and result.result_name == "scanned" and bool(found)
            and 345 <= found[-1].angle_deg <= 375,
            f"{result.result_name if result else 'no answer'}, {found[-1].angle_deg if found else 0} deg", ["F21"])
    t.confirm("turned", "Does it face about where it started, within a hand's width?", ["F21"])
    seen = {}
    for name, (angle, _) in BOXES.items():
        seen[name] = scan.nearest([r for r in found if abs(r.angle_deg - angle) <= 40])
    if not all(seen.values()):
        t.check("sees the three boxes", False, f"missing: {[n for n, r in seen.items() if r is None]}", ["F21"])
        return
    # The sensor is ahead of the robot's middle by the same length for each box.
    short = {name: BOXES[name][1] - r.distance_mm for name, r in seen.items()}
    ahead = sum(short.values()) / len(short)
    t.say(f"  the sensor is about {ahead / 10:.1f} cm ahead of the robot's middle, by these boxes")
    for name, r in seen.items():
        angle, distance = BOXES[name]
        t.check(f"{name}: at the right angle", abs(r.angle_deg - angle) <= ANGLE_DEG,
                f"{r.angle_deg} deg, expected {angle}", ["F21"])
        t.check(f"{name}: at the right distance", abs(short[name] - ahead) <= DISTANCE_MM and 0 <= ahead <= 200,
                f"{r.distance_mm / 10:.1f} cm from the sensor, {distance / 10:.0f} from the middle", ["F21"])


def run(t):
    from conq.protocol import MODE_SCAN

    robot = t.robot
    if not robot.wait_for(lambda: [s for _, s in robot.sensors() if s.gyro_status == 0], 6.0):
        t.check("gyro valid", False, "no valid gyro reading", ["F21"])
        return

    if wanted(t, "boxes", "Boxes: the three in place, nothing else near. Ready?", ["F21"]):
        boxes(t)

    if wanted(t, "quiet", "Quiet: the computer goes quiet while it turns. Ready?", ["S3"]):
        robot.run_mode(MODE_SCAN, 40, 4.0, stop=False)
        at = robot.now()
        ended = robot.wait_for(lambda: robot.mode_results(at - 0.1), 3.0)
        took = ended[0][0] - at if ended else None
        t.check("stops when the computer goes quiet", took is not None and took <= QUIET_STOP_S,
                f"{took:.2f} s" if took is not None else "no end reported", ["S3"])
        if not ended:
            robot.send(b"{S}")

    if wanted(t, "mode", "MODE: press the MODE button while it turns. Ready?", ["S1"]):
        result = robot.run_mode(MODE_SCAN, 40, STOP_WAIT_S)
        t.check("MODE stops it", result is not None and result.result_name == "stopped",
                result.result_name if result else "still running", ["S1"])
