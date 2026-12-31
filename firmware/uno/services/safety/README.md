# safety

**Layer:** services. **Version:** in `library.properties`.

The safety supervisor: the only code that decides what the motors do. It applies arming (a neutral command before driving), stops, the link timeout and the battery cutoff ([architecture](../../../../docs/architecture.md), A2).

| | |
|---|---|
| **Requirements** | F4, S1 (stops hold until a neutral command), S3 (300 ms link timeout), S4 and S5 (no driving after power-on or a reset until a neutral command), S8 (no floor: only backward), S9 (cutoff) |
| **Interface** | `SafetySupervisor`: `drive(left, right, nowMs)`, `stop()`, `setTrim(permille)` for heading hold's correction, `setNoFloor(bool)` every frame, `linkTimedOut()`, `update(nowMs, pwmLimit, driveAllowed)` returns the `MotorOutput`. Each is described in `src/safety.h`, in the form of [interface comments](../../../../docs/coding.md); `python scripts/dev.py apidocs` builds its pages |
| **Unit tests** | `tests/test_safety.cpp` |
| **Monitors** | `link timeout` in diagnostics: `uno.ino` reports `linkTimedOut()` every frame |

**No floor (S8).** `uno.ino` passes in the [line](../../devices/line/README.md) unit's floor check. While the floor is gone, the supervisor stops any command that drives a track forward, so an arc or a turn on the spot stops too. Only backward works, because the sensors are at the front. A robot that is lifted while backing up keeps going until its command ends.

Test this unit on its own with `python scripts/dev.py test safety`.
