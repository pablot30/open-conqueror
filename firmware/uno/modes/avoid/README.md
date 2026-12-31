# avoid

**Layer:** modes. **Version:** in `library.properties`. **Partly tested on the robot** on 2026-12-31 (below). The numbers were chosen on the simulated robot in the unit tests.

Obstacle avoidance. The robot stands still for a second, then drives forward. When something is within 20 cm, it stops, looks 90 degrees left and 90 degrees right by turning, and drives on towards the clearer side.

| | |
|---|---|
| **Requirements** | F7, S7 (no progress), and those of [`selfdrive`](../../services/selfdrive/README.md): S1, S3, S5, S6, S8 |
| **Interface** | `Avoider`, a `SelfDrive`. Its phases are in `AvoidPhase` |
| **Unit tests** | `tests/test_avoid.cpp`: a simulated robot with a box, corners, a dead end, a closed box, false readings, no echoes and a robot held back |
| **Robot test** | `tests/robot/avoid.py` |

## How it decides

- **It looks at 90 degrees, not 45,** because a smooth wall reflects sound like a mirror. In a square corner, the walls would be slanted at 45 degrees and could give no echo.
- **It stays facing right** unless the left is at least 5 cm clearer, which saves half a turn.
- **Both sides under 25 cm is a dead end:** it goes back the way it came.
- **One reading decides nothing.** It uses the median of three pings, about 0.1 s behind, or 2 cm at 15 cm/s.

## When it stops

A stop from anywhere, the link timeout (only if the computer started it), no floor, no echoes at all, no usable gyro, a turn that doesn't turn, three obstacles in a row without a second of driving in between, or no progress: something is within 1.5 m, but the distance changes by less than 1 cm in 2 s.

**Known gaps.** An upright smooth wall at an angle can read as clear, and then nothing notices that the robot pushes against it. Objects lower than the sensor, or beside its beam, aren't seen.

**On our robot, 2026-12-31** (40% speed, hard floor; [results](https://github.com/pablot30/open-conqueror/pull/145#issuecomment-8260285319)): it found its way out of a corner and a 50 cm wide dead end. In the corner it lightly touched the board beside it, 11 cm away, while turning on the spot. The maintainer accepts that: backing up first would mean driving where no sensor looks. A board leaning back like a ramp wasn't seen, and the robot started to climb it. A cushion was seen from 77 cm, though cloth can also give no echo.

Test this unit on its own with `python scripts/dev.py test avoid`.
