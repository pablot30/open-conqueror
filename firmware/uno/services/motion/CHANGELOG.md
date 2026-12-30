# Changelog: motion

What changed in each version of this unit, why, and the robot test behind it. The newest is on top. The rules are in [decision 0012](../../../../docs/decisions/0012-versions-and-a-stable-main.md#update-2026-12-30-changelogs).

## 0.2.0, 2026-12-17

- **What:** `Mover`: turns on the spot by an angle, straight drives for a time, and *stuck* when a turn makes no progress.
- **Why:** the modes are built from moves (F19, S7), and a turn has to work on a table and on carpet.
- **Robot test:** passed on 2026-12-29 with `moves`: 90 degree turns within 2 degrees on a table and on carpet, and *stuck* after 2.4 s when held ([#97](https://github.com/pablot30/open-conqueror/pull/97)).

## 0.1.0, 2026-11-15

- **What:** heading hold: a PI controller on the gyro's heading keeps a straight run straight.
- **Why:** the two tracks don't run at the same speed (F1, T4).
- **Robot test:** passed on 2026-11-20 with `heading_hold`: 2.14 m forward, 3.5 cm to the side, in the [increment 2 test report](../../../../docs/test-reports/2026-11-20-increment-2/README.md).

## Decisions

Only the ones that affect just this unit. The project's are in [docs/decisions](../../../../docs/decisions/README.md).

- 2026-12-17: **A move never asks for zero on both tracks while the robot is stopped,** because the supervisor would take it as the neutral command that releases a stop (S1, S5; found in review of [#97](https://github.com/pablot30/open-conqueror/pull/97)).
- 2026-12-17: **Any other command forgets the last move's id,** so a computer that reconnects can start again with any id.
- 2026-11-15: **Without a good gyro the robot drives on, uncorrected.** Heading hold never stops it.
