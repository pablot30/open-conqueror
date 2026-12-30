# Changelog: linefollow

What changed in each version of this unit, why, and the robot test behind it. The newest is on top. The rules are in [decision 0012](../../../../docs/decisions/0012-versions-and-a-stable-main.md#update-2026-12-30-changelogs).

## 0.1.0, 2026-12-29

- **What:** line tracking: a calibration sweep, following with two control loops, and a search on each side when the line is lost.
- **Why:** the first mode of increment 3 (F6, T5).
- **Robot test:** passed on 2026-12-29 with `line_tracking`, over Wi-Fi at 35% on the kit's mat: 3 laps without a search ([#135](https://github.com/pablot30/open-conqueror/pull/135)). Not tested on a second floor (F6).

## Decisions

Only the ones that affect just this unit. The project's are in [docs/decisions](../../../../docs/decisions/README.md).

- 2026-12-29: **An inner loop on the gyro's rate sets the tracks,** so the robot turns as fast as asked whatever the surface or the battery.
- 2026-12-29: **Heading hold is off in this mode,** or the two would steer against each other.
