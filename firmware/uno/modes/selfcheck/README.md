# selfcheck

**Layer:** modes. **Version:** in `library.properties`. **Run on the robot** on 2026-12-31 with 0.1.0: all passed except one point, which 0.1.1 fixes and which still needs its run there ([#154](https://github.com/pablot30/open-conqueror/pull/154)).

The robot tests its own parts and says which passed. It takes about 9 seconds: a second standing still, the sensors, the camera, and a small turn there and back with each track by itself.

| | |
|---|---|
| **Requirements** | F20, S7 (a track that doesn't turn the robot), S8 (no driving without a floor), and those of [`selfdrive`](../../services/selfdrive/README.md): S1, S3, S5, S6 |
| **Interface** | `SelfCheck`, a `SelfDrive`: `update(ModeInput, CheckInput)`, `wantsPulledUp()`, `camera(pan, tilt)`, and the report in `failed()`, `untested()`, `leftPercent()` and `rightPercent()`. Its phases are in `CheckPhase`, its parts in `CheckPart` |
| **Unit tests** | `tests/test_selfcheck.cpp`: a simulated robot with each part broken in turn, lifted, on a line, stopped in every phase, and with a silent computer |
| **Robot test** | `tests/robot/self_check.py` |

## How it judges each part

| Part | Passes when |
|---|---|
| Battery | Its reading is plausible and it isn't low |
| Gyro | It answers, reads less than 3 degrees a second while the robot stands still, and isn't frozen: a real one is never perfectly still |
| Ultrasonic | Three echoes come back within 0.6 s |
| Line sensors, each | Something is connected, and it sees a floor at least once |
| Tracks, each | By itself, it turns the robot 10 degrees the right way within 1.5 s, forward and then back. The power rises from 25% until it does |

- **Three answers, not two.** What can't be judged is *not tested*, never *passed*: the tracks without a working gyro or a floor, and the line sensors when the robot is lifted. If the battery is too low to drive, only the battery is reported.
- **An unplugged line sensor** leaves its input floating, and the UNO then tends to read whatever it measured just before, which is the sensor beside it. So the check also reads them with the UNO's own pull-ups on, which take an open input close to 1023, and calls a sensor unplugged when it reads 1015 or more with the pull-up but less than 650 without it. Both are needed: high in the air, a connected sensor reads 1016 to 1018 by itself, and unplugged ones read 184 to 191, like a light floor (measured on 2026-12-31). That is also why the no-floor stop (S8) can't notice an unplugged sensor. One unplugged sensor beside others in the air may copy them, and then it's *not tested*.
- **Forward before back.** The line sensors at the front watch for an edge while it goes forward (S8), and going back covers ground it has just left.
- **The report includes the power that turned the robot** with each track. Runs on the same floor can be compared, so a weakening track may show before it fails.

## What it can't tell

- **The camera servos and the LED give no feedback.** The camera moves to one side, the other, up, down and back to the centre, and the LED shows red, green and blue in turn, for a person to judge.
- **If both tracks fail,** the cause may be shared: the motor driver, the robot being held, or a gyro that answers but doesn't notice turning.
- **Cloth in front** gives no echo, so it fails the ultrasonic.

Test this unit on its own with `python scripts/dev.py test selfcheck`.
