# Changelog: ultrasonic

What changed in each version of this unit, why, and the robot test behind it. The newest is on top. The rules are in [decision 0012](../../../../docs/decisions/0012-versions-and-a-stable-main.md#update-2026-12-30-changelogs).

## 0.1.0, 2026-11-15

- **What:** one ping at most every 60 ms, with the echo timed by an interrupt. A missing echo is a fault, not a distance.
- **Why:** the stock firmware blocks for up to 1 s and reads 25 to 35% short (T2, T3).
- **Robot test:** `ultrasonic_ruler` on 2026-11-20 read within 1 cm at 5, 10, 30 and 200 cm, and about 2 cm short at 60, 100 and 150 cm. T3 passed by judgement, in the [increment 2 test report](../../../../docs/test-reports/2026-11-20-increment-2/README.md), and was reassessed as passed on 2026-12-17 with its new limit.

## Decisions

Only the ones that affect just this unit. The project's are in [docs/decisions](../../../../docs/decisions/README.md).

- 2026-11-20: **No offset correction.** The retest on the floor found no offset or scale error to correct ([notebook](../../../../docs/notebook/2026-11-20-battery-and-ultrasonic-measurements.md)).
- 2026-11-15: **The value of a failed reading is 0,** touching, so code that ignores its status fails towards stopping.
