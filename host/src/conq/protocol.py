"""The link protocol, as the host computer sees it.

Messages are short text inside braces at 9600 baud, so they pass through the
stock camera board's bridge unchanged. See firmware/README.md for the list.
Over Wi-Fi, the dongle (firmware/dongle/README.md) adds its own messages,
which start with W.
"""

from __future__ import annotations

from dataclasses import asdict, dataclass, fields
from typing import Any

BAUD = 9600
DONGLE_BAUD = 115200  # the R4's USB goes through its ESP32-S3, which needs this rate
PROTOCOL_VERSION = 15  # the firmware reports its own in the version message

STATES = {0: "standby", 1: "driving", 2: "stopped"}
FAULTS = {0x01: "link timeout", 0x02: "battery low", 0x04: "battery critical", 0x08: "no floor"}
# Signal statuses and diagnostic event states (docs/architecture.md, A5).
SIGNAL_STATUSES = {0: "valid", 1: "init", 2: "substitute", 3: "error", 4: "not available"}
HOLD_STATES = {0: "off", 1: "holding", 2: "substitute", 3: "no gyro"}
EVENT_STATES = {0: "not tested", 1: "prefailed", 2: "failed", 3: "prepassed", 4: "passed"}
# Diagnostic events in the order the health message lists them.
EVENTS = ["battery sensor", "frame overrun", "link timeout", "gyro comms", "ultrasonic echo"]

# Track speeds as fractions of the requested speed: (left, right).
DIRECTIONS = {
    "f": (1.0, 1.0),
    "b": (-1.0, -1.0),
    "l": (-1.0, 1.0),   # spin left on the spot
    "r": (1.0, -1.0),   # spin right on the spot
    "fl": (0.5, 1.0),
    "fr": (1.0, 0.5),
    "bl": (-0.5, -1.0),
    "br": (-1.0, -0.5),
}

STOP = b"{S}"
NEUTRAL = b"{D,0,0}"  # releases a held stop; the firmware needs it before driving
VERSION = b"{V}"
DONGLE_VERSION = b"{WV}"

# The dongle's link to the robot, from {W,state,rssi}.
LINK_STATES = {0: "looking for the robot's network", 1: "joining the robot's network",
               2: "connecting to the camera board", 3: "connected"}
LINK_CONNECTING = 2  # also the network link while it opens port 100 again
LINK_CONNECTED = 3


def reported_protocol(values: list[str]) -> int | None:
    """The protocol in a version message's fields. Protocol 1 didn't say its number."""
    if len(values) == 2:
        return 1
    try:
        return int(values[2])
    except (IndexError, ValueError):
        return None


def protocol_note(robot: int | None) -> str | None:
    """What to know when the robot, or a recording, speaks another protocol than this conq."""
    if robot is None or robot == PROTOCOL_VERSION:
        return None
    if robot > PROTOCOL_VERSION:
        return (f"the robot speaks protocol {robot} and this conq knows up to {PROTOCOL_VERSION}, so some values "
                "may be missing or mean something else. Update conq.")
    return (f"the robot speaks protocol {robot}, older than this conq's {PROTOCOL_VERSION}, so some commands and "
            "values aren't there. Flash the current firmware to get them.")


def camera_message(pan: int, tilt: int, speed: int | None = None) -> bytes:
    """Speed is degrees a second; 0 is as fast as possible; None is the firmware's default."""
    for value in (pan, tilt):
        if not 0 <= value <= 180:
            raise ValueError("camera angles are 0 to 180 degrees")
    if speed is None:
        return f"{{P,{pan},{tilt}}}".encode("ascii")
    if not 0 <= speed <= 999:
        raise ValueError("camera speed is 0 to 999 degrees a second")
    return f"{{P,{pan},{tilt},{speed}}}".encode("ascii")


def drive_message(left: int, right: int) -> bytes:
    for value in (left, right):
        if not -100 <= value <= 100:
            raise ValueError("speeds are -100 to 100 percent")
    return f"{{D,{left},{right}}}".encode("ascii")


# Moves (F19, protocol 9): {M,id,kind,value,speed} from the computer, and
# {R,id,result,turned} from the robot when the move ends. The limits match
# moveRequestValid() in firmware/uno/services/motion/.
MOVE_TURN = 1      # value: degrees, positive left; speed: the fastest rate, degrees a second
MOVE_STRAIGHT = 2  # value: tenths of a second; speed: percent, negative backward
TURN_MAX_DEG = 720
TURN_RATE_DPS = (10, 180)
STRAIGHT_MAX_DS = 100
MOVE_RESULTS = {1: "done", 2: "stuck", 3: "stopped", 4: "no gyro", 5: "timed out"}
MOVE_DONE = 1


def move_message(move_id: int, kind: int, value: int, speed: int) -> bytes:
    """A move, checked against the firmware's limits, which answers {E,1} to anything else."""
    if not 1 <= move_id <= 255:
        raise ValueError("a move's id is 1 to 255")
    if kind == MOVE_TURN:
        if value == 0 or not -TURN_MAX_DEG <= value <= TURN_MAX_DEG:
            raise ValueError(f"a turn is -{TURN_MAX_DEG} to {TURN_MAX_DEG} degrees, and not 0")
        if not TURN_RATE_DPS[0] <= speed <= TURN_RATE_DPS[1]:
            raise ValueError(f"a turn's rate is {TURN_RATE_DPS[0]} to {TURN_RATE_DPS[1]} degrees a second")
    elif kind == MOVE_STRAIGHT:
        if not 1 <= value <= STRAIGHT_MAX_DS:
            raise ValueError(f"a straight drive lasts 0.1 to {STRAIGHT_MAX_DS / 10:g} seconds")
        if speed == 0 or not -100 <= speed <= 100:
            raise ValueError("a straight drive's speed is -100 to 100 percent, and not 0")
    else:
        raise ValueError("a move is a turn (1) or straight (2)")
    return f"{{M,{move_id},{kind},{value},{speed}}}".encode("ascii")


def turn_message(move_id: int, degrees: int, rate_dps: int) -> bytes:
    return move_message(move_id, MOVE_TURN, degrees, rate_dps)


def straight_message(move_id: int, percent: int, seconds: float) -> bytes:
    tenths = round(seconds * 10)
    if not 1 <= tenths <= STRAIGHT_MAX_DS:
        raise ValueError(f"a straight drive lasts 0.1 to {STRAIGHT_MAX_DS / 10:g} seconds")
    return move_message(move_id, MOVE_STRAIGHT, tenths, percent)


@dataclass
class MoveResult:
    """The move result message: {R,id,result,turned}, sent once when a move ends."""

    move_id: int
    result: int
    turned_cdeg: int  # hundredths of a degree since the move began, positive left

    @property
    def result_name(self) -> str:
        return MOVE_RESULTS.get(self.result, str(self.result))

    @property
    def done(self) -> bool:
        return self.result == MOVE_DONE

    def to_dict(self) -> dict[str, Any]:
        return {"id": self.move_id, "result": self.result, "result_name": self.result_name,
                "turned_deg": round(self.turned_cdeg / 100, 2)}

    def describe(self) -> str:
        return f"{self.result_name}, turned {self.turned_cdeg / 100:+.1f} deg"


def parse_move_result(values: list[str]) -> MoveResult | None:
    numbers = _numbers(values, 3)
    return MoveResult(*numbers) if numbers else None


# Line tracking (F6, protocol 10): {L,id,speed} from the computer, {L,...} ten
# times a second from the robot while it runs, and {F,id,result} when it ends.
# The numbers match firmware/uno/modes/linefollow/.
LINE_SPEED = (15, 60)
LINE_DEFAULT_SPEED = 35
LINE_PHASES = {0: "idle", 1: "waiting", 2: "sweeping left", 3: "sweeping right", 4: "returning to the line",
               5: "following", 6: "searching", 7: "searching the other side"}
LINE_FOLLOWING = 5
LINE_RESULTS = {1: "stopped", 2: "line lost", 3: "no contrast between floor and line", 4: "no floor",
                5: "stuck", 6: "no gyro", 7: "timed out"}
LINE_SPACING_MM = 13.0  # between neighbouring sensors, measured on our robot
CALIBRATION = b"{C}"


def line_message(line_id: int, speed: int) -> bytes:
    if not 1 <= line_id <= 255:
        raise ValueError("a line run's id is 1 to 255")
    if not LINE_SPEED[0] <= speed <= LINE_SPEED[1]:
        raise ValueError(f"line tracking's speed is {LINE_SPEED[0]} to {LINE_SPEED[1]} percent")
    return f"{{L,{line_id},{speed}}}".encode("ascii")


@dataclass
class LineSample:
    """{L,seq,phase,rate,left,middle,right}: how dark each sensor sees, in percent."""

    seq: int       # counts messages modulo 100, one every 100 ms on the robot
    phase: int
    rate_dps: int  # the gyro's turn rate, positive left
    left: int
    middle: int
    right: int

    @property
    def phase_name(self) -> str:
        return LINE_PHASES.get(self.phase, str(self.phase))

    @property
    def position_mm(self) -> float | None:
        """Where the line is from the robot's middle, positive left. None without a line."""
        total = self.left + self.middle + self.right
        if total < 30 or min(self.left, self.middle, self.right) >= 70:
            return None
        return (self.left - self.right) * LINE_SPACING_MM / total


@dataclass
class LineResult:
    """{F,id,result}: line tracking ended. id 0 means it was started on the robot."""

    line_id: int
    result: int

    @property
    def result_name(self) -> str:
        return LINE_RESULTS.get(self.result, str(self.result))


@dataclass
class LineCalibration:
    """{C,stored,floor x3,line x3,now x3}, each left, middle, right (T5)."""

    stored: bool
    floor: list[int]
    line: list[int]
    now: list[int]

    def to_dict(self) -> dict[str, Any]:
        return asdict(self)

    def describe(self) -> str:
        def three(values: list[int]) -> str:
            return "left {}, middle {}, right {}".format(*values)

        text = f"Floor: {three(self.floor)}\nLine:  {three(self.line)}" if self.stored else "No calibration stored."
        return f"{text}\nNow:   {three(self.now)}"


# The modes that drive by distance (F7, F8, protocols 12 and 13): {A,id,mode,speed} from the
# computer, {A,...} ten times a second from the robot while one runs, and
# {Z,id,mode,result} when it ends. The numbers match firmware/uno/services/selfdrive/
# and the modes' own units.
MODE_AVOID = 2
MODE_FOLLOW = 3
MODE_CHECK = 4  # the self-check (F20, protocol 14)
MODE_SCAN = 5   # the scan (F21, protocol 15)
MODE_SPEED = (20, 50)
MODE_DEFAULT_SPEED = 40
MODE_NAMES = {MODE_AVOID: "obstacle avoidance", MODE_FOLLOW: "follow", MODE_CHECK: "self-check", MODE_SCAN: "scan"}
MODE_PHASES = {MODE_AVOID: {1: "waiting", 2: "driving", 3: "turning left", 4: "looking left", 5: "turning right",
                            6: "looking right", 7: "turning away", 8: "looking ahead"},
               MODE_FOLLOW: {1: "waiting", 2: "following", 3: "searching left", 4: "searching right",
                             5: "facing the object", 6: "looking ahead"},
               MODE_CHECK: {1: "waiting", 2: "checking the sensors", 3: "moving the camera", 4: "left track forward",
                            5: "left track back", 6: "right track forward", 7: "right track back"},
               MODE_SCAN: {1: "waiting", 2: "turning, first half", 3: "turning, second half"}}
MODE_RESULTS = {1: "stopped", 2: "no floor", 3: "no distance: the ultrasonic hears no echoes", 4: "no gyro",
                5: "stuck", 6: "boxed in", 7: "lost: nothing to follow", 8: "checked", 9: "scanned"}
MODE_CHECKED = 8
MODE_SCANNED = 9
SCAN_RANGE_MM = 4000  # what the sensor reports for nothing in range


def mode_message(run_id: int, mode: int, speed: int) -> bytes:
    if not 1 <= run_id <= 255:
        raise ValueError("a run's id is 1 to 255")
    if mode not in MODE_NAMES:
        raise ValueError(f"no such mode: {mode}")
    if not MODE_SPEED[0] <= speed <= MODE_SPEED[1]:
        raise ValueError(f"a mode's speed is {MODE_SPEED[0]} to {MODE_SPEED[1]} percent")
    return f"{{A,{run_id},{mode},{speed}}}".encode("ascii")


@dataclass
class ModeSample:
    """{A,seq,mode,phase,distance,filtered}: distances in millimetres, by the last ping and as the mode uses it.
    A scan adds the angle, and its distance is 0 if no echo came since the message before."""

    seq: int  # as in LineSample
    mode: int
    phase: int
    distance_mm: int
    filtered_mm: int  # the median of three pings; 0 while there aren't three
    angle_deg: int | None = None  # a scan's, since it started, positive left

    @property
    def phase_name(self) -> str:
        return MODE_PHASES.get(self.mode, {}).get(self.phase, str(self.phase))


@dataclass
class ModeResult:
    """{Z,id,mode,result}: a mode ended. id 0 means it was started on the robot."""

    run_id: int
    mode: int
    result: int

    @property
    def result_name(self) -> str:
        return MODE_RESULTS.get(self.result, str(self.result))


# The self-check's parts, in the order of its report's bits (CheckPart in
# firmware/uno/modes/selfcheck/), which is also the order of the LED's flashes.
CHECK_PARTS = ["battery", "gyro", "ultrasonic", "left line sensor", "middle line sensor", "right line sensor",
               "left track", "right track"]


@dataclass
class CheckReport:
    """{Q,id,failed,untested,left,right}: the self-check's report, just before its {Z}."""

    run_id: int
    failed: int
    untested: int
    left_percent: int   # the power that turned the robot with this track; 0 if none did
    right_percent: int

    @property
    def parts(self) -> dict[str, str]:
        return {name: "failed" if self.failed >> bit & 1 else "not tested" if self.untested >> bit & 1 else "passed"
                for bit, name in enumerate(CHECK_PARTS)}

    @property
    def passed(self) -> bool:
        return self.failed == 0 and self.untested == 0


def _numbers(values: list[str], count: int) -> list[int] | None:
    """The first count fields. A later protocol may add fields at the end, which are ignored."""
    try:
        numbers = [int(v) for v in values]
    except ValueError:
        return None
    return numbers[:count] if len(numbers) >= count else None


def parse_line_sample(values: list[str]) -> LineSample | None:
    numbers = _numbers(values, 6)
    return LineSample(*numbers) if numbers else None


def parse_line_result(values: list[str]) -> LineResult | None:
    numbers = _numbers(values, 2)
    return LineResult(*numbers) if numbers else None


def parse_mode_sample(values: list[str]) -> ModeSample | None:
    numbers = _numbers(values, 5)
    if numbers and numbers[1] == MODE_SCAN:
        numbers = _numbers(values, 6)
    return ModeSample(*numbers) if numbers else None


def parse_mode_result(values: list[str]) -> ModeResult | None:
    numbers = _numbers(values, 3)
    return ModeResult(*numbers) if numbers else None


def parse_check_report(values: list[str]) -> CheckReport | None:
    numbers = _numbers(values, 5)
    return CheckReport(*numbers) if numbers else None


def parse_calibration(values: list[str]) -> LineCalibration | None:
    numbers = _numbers(values, 10)
    return LineCalibration(numbers[0] == 1, numbers[1:4], numbers[4:7], numbers[7:10]) if numbers else None


def direction_speeds(direction: str, speed: int) -> tuple[int, int]:
    """Left and right percentages for a direction such as "f" or "bl"."""
    if direction not in DIRECTIONS:
        raise ValueError("direction must be one of: " + " ".join(DIRECTIONS))
    if not 1 <= speed <= 100:
        raise ValueError("speed is 1 to 100 percent")
    left, right = DIRECTIONS[direction]
    return round(left * speed), round(right * speed)


@dataclass
class Telemetry:
    ms: int  # since power-on; from protocol 8 it wraps every 65.536 s
    state: int
    left_pwm: int
    right_pwm: int
    battery_mv: int
    faults: int
    # Protocols 2 to 7 only; from protocol 8 they're in the health message.
    longest_frame_us: int | None = None
    battery_status: int | None = None

    @property
    def state_name(self) -> str:
        return STATES.get(self.state, str(self.state))

    @property
    def battery_status_name(self) -> str | None:
        if self.battery_status is None:
            return None
        return SIGNAL_STATUSES.get(self.battery_status, str(self.battery_status))

    @property
    def fault_names(self) -> list[str]:
        return [name for bit, name in FAULTS.items() if self.faults & bit]

    def to_dict(self) -> dict[str, Any]:
        data = asdict(self)
        data["state_name"] = self.state_name
        data["fault_names"] = self.fault_names
        data["battery_status_name"] = self.battery_status_name
        return data

    def describe(self) -> str:
        faults = ", ".join(self.fault_names) or "none"
        battery = f" ({self.battery_status_name})" if self.battery_status_name else ""
        frame = f", longest frame {self.longest_frame_us} us" if self.longest_frame_us is not None else ""
        return (f"{self.state_name}, PWM left {self.left_pwm} right {self.right_pwm}, "
                f"battery {self.battery_mv / 1000:.2f} V{battery}, faults: {faults}{frame}")


@dataclass
class LinkStatus:
    state: int
    rssi_dbm: int  # 0 when not on the robot's network

    @property
    def connected(self) -> bool:
        return self.state == LINK_CONNECTED

    def describe(self) -> str:
        name = LINK_STATES.get(self.state, f"state {self.state}")
        return f"{name}, {self.rssi_dbm} dBm" if self.rssi_dbm else name


def parse_link_status(values: list[str]) -> LinkStatus | None:
    try:
        return LinkStatus(int(values[0]), int(values[1]))
    except (IndexError, ValueError):
        return None


def parse_message(body: str) -> tuple[str, list[str]]:
    """Splits a message body (without braces) into its type and fields."""
    parts = body.split(",")
    return parts[0], parts[1:]


def parse_telemetry(values: list[str]) -> Telemetry | None:
    """Accepts protocol 8 (6 fields), protocol 1 (7) and protocols 2 to 7 (8).
    More fields than that come from a later protocol, and are ignored. So
    telemetry can't grow by only one or two fields: they'd be read as old ones."""
    if len(values) > 8:
        values = values[:6]
    if len(values) not in (6, 7, 8):
        return None
    try:
        return Telemetry(*(int(v) for v in values))
    except ValueError:
        return None


@dataclass
class Health:
    """The health message, protocol 8: {H,skipped,frame,bstat,event0,event1,...}."""

    skipped_frames: int
    longest_frame_us: int  # longest frame's work since the last health message (T2)
    battery_status: int    # the battery reading's signal status
    events: dict[str, int]

    @property
    def battery_status_name(self) -> str:
        return SIGNAL_STATUSES.get(self.battery_status, str(self.battery_status))

    def to_dict(self) -> dict[str, Any]:
        return {"skipped_frames": self.skipped_frames, "longest_frame_us": self.longest_frame_us,
                "battery_status": self.battery_status, "battery_status_name": self.battery_status_name,
                "events": {name: EVENT_STATES.get(state, str(state)) for name, state in self.events.items()}}

    def describe(self) -> str:
        events = ", ".join(f"{name}: {EVENT_STATES.get(state, state)}" for name, state in self.events.items())
        return (f"{events}; frames skipped: {self.skipped_frames}; longest frame {self.longest_frame_us} us; "
                f"battery reading {self.battery_status_name}")


@dataclass
class Sensors:
    """The sensor message:
    {G,heading,rate,gyro_status,distance,distance_status,hold,correction}.
    Protocols 3 and 4 had the first three fields, protocol 5 five."""

    heading_cdeg: int  # 0 to 35999 hundredths of a degree since power-on
    rate_cdps: int     # hundredths of a degree per second
    gyro_status: int   # signal status
    distance_mm: int | None = None  # ultrasonic distance in millimetres; protocol 5 and later
    distance_status: int | None = None  # its signal status
    hold: int | None = None  # heading hold state: protocol 7 and later
    correction_permille: int | None = None  # its correction, tenths of a percent, positive turns left

    @property
    def gyro_status_name(self) -> str:
        return SIGNAL_STATUSES.get(self.gyro_status, str(self.gyro_status))

    @property
    def hold_name(self) -> str | None:
        return None if self.hold is None else HOLD_STATES.get(self.hold, str(self.hold))

    @property
    def distance_status_name(self) -> str | None:
        if self.distance_status is None:
            return None
        return SIGNAL_STATUSES.get(self.distance_status, str(self.distance_status))

    def to_dict(self) -> dict[str, Any]:
        data = asdict(self)
        data["gyro_status_name"] = self.gyro_status_name
        data["distance_status_name"] = self.distance_status_name
        data["hold_name"] = self.hold_name
        return data

    def describe(self) -> str:
        text = (f"heading {self.heading_cdeg / 100:.1f} deg, turning {self.rate_cdps / 100:.2f} deg/s "
                f"(gyro {self.gyro_status_name})")
        if self.distance_mm is not None:
            # Only a valid distance is a measurement; the rest are placeholders.
            shown = f"{self.distance_mm / 10:.1f} cm" if self.distance_status == 0 else "no distance"
            text += f", ultrasonic {shown} ({self.distance_status_name})"
        if self.hold is not None:
            text += f", heading hold {self.hold_name}"
            if self.hold in (1, 2):
                text += f" ({(self.correction_permille or 0) / 10:+.1f}%)"
        return text


def parse_sensors(values: list[str]) -> Sensors | None:
    try:
        numbers = [int(v) for v in values]
    except ValueError:
        return None
    if len(numbers) == 3:  # protocol 3 and 4
        return Sensors(*numbers)
    if len(numbers) in (5, 6):  # protocol 5
        return Sensors(*numbers[:5])
    if len(numbers) >= 7:  # protocol 7; later fields are ignored
        return Sensors(*numbers[:7])
    return None


IR_KINDS = {0: "key", 1: "repeat", 2: "unreadable", 3: "release"}


@dataclass
class IrCode:
    """The IR message: {K,address,command,kind}. Kind 0 is a key's code, 1 its
    repeat code (sent once per hold, with the code of the key held), and 2 a
    burst of pulses the firmware couldn't read (address is the pulse count), and 3 that
    a held key stopped sending codes, so the robot stopped."""

    address: int
    command: int
    kind: int

    @property
    def kind_name(self) -> str:
        return IR_KINDS.get(self.kind, str(self.kind))

    @property
    def is_key(self) -> bool:
        return self.kind == 0

    def to_dict(self) -> dict[str, Any]:
        data = asdict(self)
        data["kind_name"] = self.kind_name
        return data

    def describe(self) -> str:
        if self.kind == 2:
            return f"unreadable burst of {self.address} pulses"
        if self.kind == 3:
            return "key released"
        return f"{self.kind_name} address 0x{self.address:04X} command 0x{self.command:02X}"


def parse_ir(values: list[str]) -> IrCode | None:
    try:
        numbers = [int(v) for v in values]
    except ValueError:
        return None
    return IrCode(*numbers[:3]) if len(numbers) >= 3 else None


def parse_health(values: list[str]) -> Health | None:
    try:
        numbers = [int(v) for v in values]
    except ValueError:
        return None
    if len(numbers) < 3:
        return None
    events = numbers[3:]
    names = EVENTS + [f"event {i}" for i in range(len(EVENTS), len(events))]
    return Health(numbers[0], numbers[1], numbers[2], dict(zip(names, events)))


class MessageSplitter:
    """Collects bytes from the robot into message bodies."""

    def __init__(self) -> None:
        self._body: list[str] | None = None

    def feed(self, data: bytes) -> list[str]:
        bodies = []
        for char in data.decode("ascii", errors="replace"):
            if char == "{":
                self._body = []
            elif char == "}" and self._body is not None:
                bodies.append("".join(self._body))
                self._body = None
            elif self._body is not None:
                self._body.append(char)
        return bodies
