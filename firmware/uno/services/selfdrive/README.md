# selfdrive

**Layer:** services. **Version:** in `library.properties`. **Not run on the robot yet.**

What the modes that drive by the ultrasonic distance share: starting, staying alive, the reasons to stop, the filtered distance and measured turns. [`avoid`](../../modes/avoid/README.md) and [`follow`](../../modes/follow/README.md) build on it. So do [`scan`](../../modes/scan/README.md), which only measures while it turns, and [`selfcheck`](../../modes/selfcheck/README.md), which drives by the gyro but starts, stops and stays alive the same way.

| | |
|---|---|
| **Requirements** | S1 and S5 (never releases a stop), S3 (a run from the computer expires like a drive command), S6 (stands still for a second first), S7 (a turn that doesn't turn), S8 (ends when there's no floor), A5 (gyro and distance status) |
| **Interface** | `request(id, speed, nowMs)` from the computer, `startLocal(speed, nowMs)` from a key on the remote, `cancel()`, `active()`, `phase()`, `id()`, `distanceMm()`. A mode derives from `SelfDrive`, calls `begin()` first in its `update(ModeInput)`, and returns a `ModeStep`. The self-check calls `allowed()` and `advance()` instead, the two halves of `begin()` without its floor and gyro rules. A `ModeStep` holds tracks to ask the supervisor for, or a stop, and the `ModeResult` when it ends |
| **Unit tests** | Through the modes that use it, in a simulated world ([distance_world.h](../../../testing/distance_world.h)) with the real `safety`, `motion` and `ultrasonic` units |

## How it works

- **Turns** use a `Mover` (F19) of their own, so they are measured with the gyro and report *stuck*. The robot stands still for 0.2 s before each one. They turn at up to 60 degrees a second, unless the mode asks for another rate.
- **Measuring** also waits 0.2 s, for old echoes to die away, then takes the median of three new pings. Without three echoes in 0.6 s the distance is 0, which means unknown and never clear.
- **Ids** work as for moves and line tracking: the same id keeps a run alive, and the id of a finished run is ignored.

The modes run one at a time, and `uno.ino` sees to that.
