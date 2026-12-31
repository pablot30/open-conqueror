# linefollow

**Layer:** modes. **Version:** in `library.properties`. **Tested on the robot** on 2026-12-29, on the kit's printed mat at 35% speed, over Wi-Fi: 3 laps of about 19.7 s without a search, 1.9 mm from the line (rms) on straights and 5.1 mm on curves. A curve needs that offset, because the robot steers in proportion to its position. It also searched both ways and stopped at the end of the line, stopped 0.25 s after the computer went quiet, and started with key 1 and stopped with OK and with MODE. The gains and limits come from the simulated robot in the unit tests and needed no change. Not tested on a second floor yet (F6).

Line tracking. The robot stands still for a second, turns 60 degrees each way to calibrate the line sensors, returns to the line and follows it. When it loses the line, it searches 100 degrees towards the side where it last saw it, then 100 degrees the other way, then stops.

| | |
|---|---|
| **Requirements** | F6, T5 (calibrates each sensor), S1 and S5 (never releases a stop), S3 (a run from the computer expires like a drive command), S6 (starts from a stop), S7 (reports *stuck*), A5 (gyro status) |
| **Interface** | `LineFollower::request(id, speed, nowMs)` from the computer, `startLocal(speed, nowMs)` from key 1 on the IR remote, `cancel()`, and `update(LineInput)`, which returns a `LineStep`: tracks to ask the supervisor for, or a stop, and the `LineResult` when it ends |
| **Unit tests** | `tests/test_linefollow.cpp`: a simulated tank and sensors on a copy of the ELEGOO mat, a square corner, a line that ends and a blank floor, with the real `line` and `safety` units |
| **Robot test** | `tests/robot/line_tracking.py` |

## How it steers

Two loops. The outer one asks for a turn rate proportional to the line's position. The inner one, a PI controller on the gyro's rate, sets the tracks so that the robot really turns that fast, whatever the surface or the battery.

- **No derivative term.** The sensors sit a distance L ahead of the point the robot turns about, so they see its heading as well as its offset. With speed v and gain K, the outer loop is about s² + K·L·s + K·v = 0: L gives the damping, and K = 4v/L² makes it critical. We use v = 10 cm/s and L = 6.2 cm, read off a photo with a ruler.
- **Slows in tight turns.** With its inner track stopped, a tank can't turn tighter than half its effective width, and skidding makes that about as large as the mat's 19 cm curves. So above 25 degrees a second it drives forward less, and at 90 it turns on the spot.
- **Heading hold is off** in this mode, or the two would steer against each other.

## When it stops

A stop from anywhere, the link timeout (only if the computer started it), no line after both searches, all three sensors dark for 0.3 s (lifted, or past an edge), too little contrast, the gyro failing, or a turn that doesn't turn. A line across the path is dark for about 0.2 s, so it passes. This rule replaces the supervisor's faster floor check (S8) while this mode runs, because that one stops on a line across the path. A run doesn't start without a floor. A table's edge hasn't been tested.

Test this unit on its own with `python scripts/dev.py test linefollow`.
