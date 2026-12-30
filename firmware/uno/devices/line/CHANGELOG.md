# Changelog: line

What changed in each version of this unit, why, and the robot test behind it. The newest is on top. The rules are in [decision 0012](../../../../docs/decisions/0012-versions-and-a-stable-main.md#update-2026-12-30-changelogs).

## 0.1.0, 2026-12-29

- **What:** reads the three line sensors, calibrates each one, says where the line is, and keeps the calibration in EEPROM.
- **Why:** line tracking that calibrates itself (F6, T5).
- **Robot test:** passed on 2026-12-29 with `line_tracking`, on the kit's mat. The calibration was the same after a power cycle ([#135](https://github.com/pablot30/open-conqueror/pull/135)). Not tested on a second floor.

## Decisions

Only the ones that affect just this unit. The project's are in [docs/decisions](../../../../docs/decisions/README.md).

- 2026-12-29: **Each sensor has its own calibration,** because the right one reads about 100 counts lower than the others on every surface.
- 2026-12-29: **The stored record has a CRC,** so a power cut during the write gives no calibration rather than a wrong one.
