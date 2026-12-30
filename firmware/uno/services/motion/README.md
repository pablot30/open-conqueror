# motion

**Layer:** services. **Version:** in `library.properties`. **Tested on the robot on 2026-11-20,** with `heading_hold`, in the [increment 2 test report](../../../../docs/test-reports/2026-11-20-increment-2/README.md).

Heading hold. While both tracks are commanded equal, at 15% or faster, the robot should drive straight, so this holds the heading it had when the run began. A small PI controller on the gyro's heading asks for a correction: a few percent added to one track and taken from the other.

Moves (F19): turn on the spot by an angle, or drive straight for a time. A turn controls its turn rate with the gyro, so it works on a table and on carpet, and reports *stuck* when even full power doesn't turn it. Speed holding comes later.

| | |
|---|---|
| **Requirements** | F1 (hold a straight line with the gyro), T4 (correct drift down to 0.5 degrees a second), F19 (moves by angle and time), S7 (stop when a turn makes no progress), S3 (a move from the link expires like a drive command), A5 (use a signal only while its status allows it) |
| **Interface** | `HeadingHold::update(HoldInput)` returns a `HoldOutput` (correction in tenths of a percent, positive turns left, and a `HoldState`); `headingError(to, from)`. `Mover::request(MoveRequest, nowMs)`, `cancel()`, and `update(MoveInput)`, which returns a `MoveStep`: tracks to ask the supervisor for, whether to stop, and the `MoveResult` when the move ends. The constants are in `config::` in `motion.h` |
| **Unit tests** | `tests/test_motion.cpp`, with two simple simulated robots: one that turns at a rate set by its track difference plus a steady drift, for heading hold, and one that turns on the spot only above a threshold of power, like tracks skidding on a table or a carpet, for moves. `tests/uses.txt` compiles in the `safety` unit, so a move also runs against the real supervisor |
| **Monitors** | None of its own. It reacts to the gyro's: see below |
| **Robot tests** | `tests/robot/heading_hold.py` (floor, 2 m, over the robot's Wi-Fi or a long USB cable). `tests/robot/moves.py` for moves (table, carpet and held), passed on 2026-12-29 ([#97](https://github.com/pablot30/open-conqueror/pull/97)). The firmware connects moves to the link in `uno.ino`, and `conq turn` and `conq straight` send them |

## What it does with the gyro's status

| Gyro signal | Heading hold |
|---|---|
| **valid** | Holds the heading captured at the start of the run |
| **substitute** | Keeps the last correction for up to 200 ms (the heading integrates the last rate), then drives without correction |
| **init, error, not available** | Drives without correction, and drops the captured heading. When the gyro is valid again it holds the heading it has *then* |
| `gyro comms` event confirmed (reaction `kInhibitHeadingHold`) | Treated as *error* until the event heals, even while the signal reads substitute |

The state goes out in the sensor message: 0 off (not a straight run), 1 holding, 2 substitute, 3 no gyro. Driving is never stopped because of the gyro.

## How it works

- **Straight run.** Both tracks equal and at least 15% either way. Anything else (a turn, an arc, a stop) clears the controller. Changing speed on a straight run keeps the hold; going from forward to backward starts a new one.
- **Controller.** The error is the shortest way round from the target to the heading. The output is `Kp × error + Ki × ∫error`, limited to ±5%, with no wind-up: the integral stops growing while the output is at its limit. `Kp` is 1% for each degree and `Ki` 1% for each degree held for a second. **These two numbers began as guesses.** The floor test of 2026-11-20 kept them, and the 15% minimum and the 5% limit, as they were: corrections stayed under 4.2% and the heading within about 1° ([notebook](../../../../docs/notebook/2026-11-20-heading-hold-on-the-floor.md)).
- **Sign.** A positive heading is counterclockwise, as in the gyro unit. Drifting left (heading rises) gives a negative correction, which slows the right track and speeds up the left. A robot turns the same way for a given track difference whether it drives forward or backward.
- **The correction is a trim, not a command.** `SafetySupervisor::setTrim` applies it to the motors only while driving, limits it to 6% itself, and doesn't count it as a command: it can't keep the link timeout from firing (S3), arm the supervisor or restart a stopped robot (S1, S5). The supervisor remains the only code that sets the motors.

## Moves

- **A turn** aims for a turn rate that falls as it nears the target: 3 degrees a second for each degree to go, between 15 degrees a second and the rate asked for. A PI controller on the gyro's rate sets the power, starting from the remote's 40%. It ends within 2 degrees of the target, and the robot brakes. The angle counts every frame's heading change, so turns of more than half a circle work. The gains and limits began as guesses, and passed the robot check of 2026-12-29 unchanged: quarter turns ended within 2 degrees, on a table and on carpet.
- **Stuck (S7).** At full power, turning at less than a quarter of the rate it aims for, for a second: the move ends and asks for a stop. No turn takes more than 10 s.
- **A straight drive** asks for equal tracks for its time. Heading hold keeps it straight, as for any straight run, so it drives even without the gyro.
- **Through the supervisor.** A move asks the supervisor for tracks every frame, with the time the request was last refreshed. A move from the link must be resent within 300 ms, or the supervisor's link timeout stops it (S3). If the supervisor stops or refuses it (a stop, no neutral command, the battery), the move ends as *stopped*. When a move ends by itself, it asks for a stop, so the next move needs a neutral command first (S1). A move never asks for zero on both tracks unless the supervisor is already driving: that would be the neutral command that releases a stop, and only a deliberate command may release one (S1, S5).
- **Ids.** Each move has an id from 1 to 255. The same id again refreshes a running move, and is ignored once that move has ended, so a late resend can't start it again. Any other command, such as the neutral command that comes before every move, forgets the ended move's id, so a computer that reconnects can use any id.

Test this unit on its own with `python scripts/dev.py test motion`.
