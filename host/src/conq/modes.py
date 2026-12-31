"""The messages of modes whose firmware waits for its robot test, so that the
replay and live pages can show them from the first run (D7).

Protocols 11 to 15: the no-floor fault (S8), obstacle avoidance (F7), follow
(F8), the self-check (F20) and the scan (F21). That firmware's branches add the same names to
protocol.py. This copy is only for reading, and stays apart so that they merge
without conflicts. Once they have, use protocol.py's and delete this file
(issue #183). A test compares the two.
"""

from __future__ import annotations

READS_PROTOCOL = 15

FAULTS = {0x08: "no floor"}
MODE_NAMES = {2: "obstacle avoidance", 3: "follow", 4: "self-check", 5: "scan"}
MODE_PHASES = {
    2: {1: "waiting", 2: "driving", 3: "turning left", 4: "looking left", 5: "turning right", 6: "looking right",
        7: "turning away", 8: "looking ahead"},
    3: {1: "waiting", 2: "following", 3: "searching left", 4: "searching right", 5: "facing the object",
        6: "looking ahead"},
    4: {1: "waiting", 2: "checking the sensors", 3: "moving the camera", 4: "left track forward", 5: "left track back",
        6: "right track forward", 7: "right track back"},
    5: {1: "waiting", 2: "turning, first half", 3: "turning, second half"}}
MODE_RESULTS = {1: "stopped", 2: "no floor", 3: "no distance: the ultrasonic hears no echoes", 4: "no gyro",
                5: "stuck", 6: "boxed in", 7: "lost: nothing to follow", 8: "checked", 9: "scanned"}
MODE_AVOID = 2
MODE_FOLLOW = 3
MODE_CHECK = 4
MODE_SCAN = 5
BY_DISTANCE = (MODE_AVOID, MODE_FOLLOW)  # they drive around, at the speed asked for
# In the order of the report's bits.
CHECK_PARTS = ["battery", "gyro", "ultrasonic", "left line sensor", "middle line sensor", "right line sensor",
               "left track", "right track"]


def numbers(values: list[str], count: int) -> list[int] | None:
    """The first count fields; a later protocol may add more."""
    try:
        return [int(v) for v in values[:count]] if len(values) >= count else None
    except ValueError:
        return None


def mode_name(mode: int) -> str:
    return MODE_NAMES.get(mode, f"mode {mode}")


def describe_check(failed: int, untested: int, left: int, right: int) -> str:
    """The self-check's report in one line."""
    def parts(bits: int) -> str:
        return ", ".join(name for bit, name in enumerate(CHECK_PARTS) if bits >> bit & 1)
    found = [f"{word}: {parts(bits)}" for word, bits in (("failed", failed), ("not tested", untested & ~failed))
             if bits]
    power = f"Power that turned it: left track {left}%, right track {right}%"
    return f"Self-check: {'; '.join(found) or 'every part passed'}. {power}"
