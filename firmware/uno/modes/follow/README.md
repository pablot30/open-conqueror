# follow

**Layer:** modes. **Version:** in `library.properties`. **Not run on the robot yet:** the numbers come from the simulated robot in the unit tests.

Follow. The robot stands still for a second, then keeps about 20 cm from the object ahead. With nothing within 60 cm for half a second, it searches up to 90 degrees left, then up to 90 degrees right of where it started, then stops.

| | |
|---|---|
| **Requirements** | F8, S7 (no progress), and those of [`selfdrive`](../../services/selfdrive/README.md): S1, S3, S5, S6, S8 |
| **Interface** | `Follower`, a `SelfDrive`. Its phases are in `FollowPhase` |
| **Unit tests** | `tests/test_follow.cpp`: a simulated robot with a box that stands still, moves, stops, comes closer, disappears or stands to one side, and tracks that don't match the guesses |
| **Robot test** | `tests/robot/follow.py` |

## How it follows

- **Speed in proportion to the distance error,** 1.5 cm/s for each centimetre, up to the speed asked for. The distance adds up the robot's speed by itself, so this settles on a standing object without an integral term. Behind a moving one it lags: about 7 cm at 10 cm/s. An integral would remove the lag, but overshoot towards an object that stops.
- **It never drives backward,** because nothing sees an edge behind it. If the object comes closer, it waits.
- **Finding the object.** The first echo comes from the edge of the beam, so the robot turns 10 degrees further to face it. That number is a guess until the beam is measured.
- **One search at a time.** It searches again only after following for a second, so it can't search for ever.

## When it stops

A stop from anywhere, the link timeout (only if the computer started it), nothing found after both sides, no floor, no echoes at all, no usable gyro, a turn that doesn't turn, or no progress: more than 5 cm too far, and the distance stays within 5 mm for 10 s of driving. That is slow on purpose, since following something at a perfectly even speed looks the same as being held back.

**Known gaps.** The robot can't tell an object from a wall: a search near a wall finds the wall. It has one fixed sensor, so it knows how far the object is but not to which side, and loses an object that moves sideways.

Test this unit on its own with `python scripts/dev.py test follow`.
