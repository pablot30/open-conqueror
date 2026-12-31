# scan

**Layer:** modes. **Version:** in `library.properties`. **Not run on the robot yet:** the numbers come from the simulated robot in the unit tests.

The robot turns once on the spot, slowly and to the left, and measures the distance all the way round, so that the computer can draw what is around it. It takes about 12 seconds, with the second it stands still first.

| | |
|---|---|
| **Requirements** | F21, S8 (ends when there's no floor), and those of [`selfdrive`](../../services/selfdrive/README.md): S1, S3, S5, S6, S7 |
| **Interface** | `Scanner`, a `SelfDrive`: `update(ModeInput)`, `readingMm()` with its `angleDeg()`, and `reported()` once they've been sent. Its phases are in `ScanPhase` |
| **Unit tests** | `tests/test_scan.cpp`: boxes at known places, missing echoes, a second scan, and every way it can end early, in each half |
| **Robot test** | `tests/robot/scan.py` |

## How it works

- **It measures while it turns,** at 30 degrees a second. The sensor pings about every 0.06 s, and a reading goes out every 0.1 s, so there is one about every 3 degrees. Stopping at each angle would take several times as long, and wouldn't see more: the beam is about 30 degrees wide (the usual figure for this type of sensor, not measured on ours).
- **The angle is the gyro's,** added up from where the robot started. If it slips or overshoots, the readings still say where it really faced.
- **Two halves,** with a pause of 0.2 s in between, because a turn may last at most 10 s ([`motion`](../../services/motion/README.md)).
- **No echo is reported as 0,** never as the last distance, which would draw a wall that isn't there. Cloth and slanted walls give no echo. Nothing in range reads as 4000 mm.
- **The readings are raw,** one ping each, so a false one now and then is expected. The computer has all of them, so it can filter better than the robot.
- **Only the computer starts it** (`conq scan`): the drawing needs a computer, and F10 has no key for it.

Distances count from the sensor, at the robot's front, not from the point it turns around. `scan.py` measures how far apart the two are.

Test this unit on its own with `python scripts/dev.py test scan`.
