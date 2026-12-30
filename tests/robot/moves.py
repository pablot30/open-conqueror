"""Moves by angle and time: the robot turns on the spot by an angle and drives straight for a time with the gyro, and a turn that can't turn reports stuck and stops."""

REQUIREMENTS = ["F19", "S7"]
MOVES = True
SETUP = """Battery charged. Robot on a hard, smooth surface: the floor, or a
table at least 80 cm by 60 cm with the robot in its middle, facing a long
side, and nothing within 30 cm of it. The straight drive needs 60 cm
clear in front of the robot: on the table, it asks you to move the robot
to one end first. Best over the robot's own Wi-Fi
(--port tcp:192.168.4.1), Upload-Cam switch on Cam, after the steps that
protect the computer in docs/tools.md, "Joining the robot's network"
(firewall on, sharing off, routes checked): the turns add up to a full
circle, which would wind up a USB cable. Over USB, give the cable slack and
guide it by hand. For the second part, a carpet or rug if there is one."""
BRIEF = """The tracks move, in three parts, about 3 minutes in all. Keep the
robot still for the first 3 seconds: the gyro calibrates. Stay beside it,
with a hand free to press the MODE button, which stops it at any time.

1. On the table or floor: it turns on the spot 90 degrees left, then 90
   degrees right, then a full circle left, each up to 90 degrees a second,
   with a pause between. Then it asks you to put the robot where it has
   60 cm clear in front: on the table, at one end, facing along its length.
   It drives straight forward at 30% for 2 seconds, about 10 to 20 cm.
   Watch that it turns in place, stops close to where it started facing,
   and drives straight.
2. Carpet: it asks whether there is one. If you say yes, it asks you to put
   the robot on the carpet, and turns it 90 degrees left there, raising the
   power if the carpet holds the tracks.
3. Held: it asks you to hold the robot firmly by its body with both hands,
   tracks on the surface, fingers well away from the tracks and wheels. It
   then asks for a 90 degree left turn: the tracks push at up to full power
   for 2 to 4 seconds, then the robot must stop by itself and report
   "stuck". Let go only when the tracks have stopped.

Questions can be answered in advance: --answer carpet=no skips part 2."""

TURNS = [90, -90, 360]
RATE_DPS = 90
TOLERANCE_CDEG = 500    # F19: within 5 degrees of the angle asked for
AGREE_CDEG = 300        # the sensor message's heading and the move's own count
STRAIGHT_PERCENT = 30
STRAIGHT_S = 2.0
STRAIGHT_CLEAR_CM = 60  # in front of the robot: at least three times what it should travel
HOLDING_SHARE = 0.6     # of sensor messages during the drive; the first ones come before the hold starts
STUCK_WITHIN_S = 4.0    # S7
SETTLE_S = 1.0
OPERATOR_WAIT_S = 20.0  # when nobody can press Enter, the time to put the robot in place


def heading_change(start, end):
    return (end - start + 18000) % 36000 - 18000


def heading_now(robot):
    sensors = [s for _, s in robot.sensors() if s.gyro_status == 0]
    return sensors[-1].heading_cdeg if sensors else None


def ask(t, key, question):
    """A yes/no answer that steers the test, not a check. None if nobody answered."""
    answer = t.answers.get(key)
    if answer is None and t.interactive:
        answer = input(f"{question} [y/n] ").strip()
    if answer is None:
        return None
    return answer.lower() in ("y", "yes", "true", "1")


def wait_for_operator(t, text):
    t.say(text)
    if t.interactive:
        input("Press Enter when ready. ")
    else:
        t.say(f"  (waiting {OPERATOR_WAIT_S:.0f} s)")
        t.wait(OPERATOR_WAIT_S)
    t.wait(SETTLE_S)  # hands off, and the robot still


def one_turn(t, where, degrees):
    robot = t.robot
    t.step(f"{where}: turn {degrees:+d} degrees")
    before = heading_now(robot)
    result = robot.turn(degrees, RATE_DPS)
    t.wait(SETTLE_S)
    after = heading_now(robot)
    name = f"{where}: turn {degrees:+d}"
    if not t.check(f"{name} done", result is not None and result.done,
                   result.describe() if result else "no result from the robot", ["F19"]):
        return
    miss = result.turned_cdeg - degrees * 100
    t.check(f"{name} within 5 degrees", abs(miss) <= TOLERANCE_CDEG,
            f"turned {result.turned_cdeg / 100:+.1f} deg, {miss / 100:+.1f} off", ["F19"])
    if before is None or after is None:
        t.check(f"{name}: gyro heading agrees", False, "no valid sensor message", ["F19"])
        return
    # Where the move's own count says the heading should be, modulo a full
    # circle, against the sensor message once the robot has settled.
    expected = (before + result.turned_cdeg) % 36000
    gap = heading_change(expected, after)
    t.check(f"{name}: gyro heading agrees", abs(gap) <= AGREE_CDEG,
            f"heading {before / 100:.1f} -> {after / 100:.1f} deg after settling, "
            f"{gap / 100:+.1f} from the move's count", ["F19"])


def straight(t):
    robot = t.robot
    wait_for_operator(t, f"Put the robot where it has {STRAIGHT_CLEAR_CM} cm clear in front of it: on the table, "
                         "at one end, facing along its length. Take your hands off.")
    t.step(f"table: straight at {STRAIGHT_PERCENT}% for {STRAIGHT_S:.0f} s")
    since = robot.now()
    result = robot.straight(STRAIGHT_PERCENT, STRAIGHT_S)
    until = robot.now()
    t.wait(SETTLE_S)
    t.check("table: straight done", result is not None and result.done,
            result.describe() if result else "no result from the robot", ["F19"])
    samples = [s for at, s in robot.sensors(since + 0.3) if at <= until]
    holding = [s for s in samples if s.hold == 1]
    t.check("table: heading hold held the straight drive",
            bool(samples) and len(holding) >= HOLDING_SHARE * len(samples),
            f"holding in {len(holding)} of {len(samples)} sensor messages; states seen: "
            f"{sorted({str(s.hold_name) for s in samples})}", ["F19"])


def held(t):
    robot = t.robot
    wait_for_operator(t, "Hold the robot firmly by its body with both hands, tracks on the surface and "
                         "fingers away from the tracks. Keep holding until the tracks stop.")
    t.step("held: turn +90 degrees")
    since = robot.now()
    result = robot.turn(90, RATE_DPS)
    results = [(at, r) for at, r in robot.move_results(since) if result is not None and r.move_id == result.move_id]
    took = results[0][0] - since if results else None
    t.check("held: reported stuck", result is not None and result.result_name == "stuck",
            result.describe() if result else "no result from the robot", ["S7"])
    t.check("held: within 4 s", took is not None and took <= STUCK_WITHIN_S,
            f"{took:.1f} s" if took is not None else "no result", ["S7"])
    t.wait(0.5)
    after = [x for at, x in robot.telemetry(robot.now() - 0.3)]
    stopped = bool(after) and all(x.state != 1 and x.left_pwm == 0 and x.right_pwm == 0 for x in after)
    t.check("held: motors stopped", stopped,
            f"last telemetry: {after[-1].describe()}" if after else "no telemetry", ["S7"])
    t.say("You can let go now.")


def run(t):
    robot = t.robot
    valid = robot.wait_for(lambda: [s for _, s in robot.sensors() if s.gyro_status == 0], 6.0)
    if not valid:
        t.check("gyro valid", False, "no valid gyro reading", ["F19"])
        return
    t.wait(1.0)
    for degrees in TURNS:
        one_turn(t, "table", degrees)
        t.wait(1.0)
    straight(t)

    carpet = ask(t, "carpet", "Is there a carpet or rug to test on?")
    if carpet:
        wait_for_operator(t, "Put the robot on the carpet, with 30 cm clear around it, and take your hands off.")
        one_turn(t, "carpet", 90)
    else:
        t.results.append({"check": "carpet: turn +90", "status": "skipped", "requirements": ["F19"],
                          "detail": "no carpet" if carpet is False else "not asked: give --answer carpet=yes or no"})
        t.say("  SKIP carpet: " + ("no carpet" if carpet is False else "no answer"))

    held(t)
