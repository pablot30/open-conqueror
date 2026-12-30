# Changelog: gyro

What changed in each version of this unit, why, and the robot test behind it. The newest is on top. The rules are in [decision 0012](../../../../docs/decisions/0012-versions-and-a-stable-main.md#update-2026-12-30-changelogs).

## 0.1.0, 2026-11-12

- **What:** turn rate and heading from the MPU6050, with a calibration at power-on.
- **Why:** driving straight and turning by an angle need a heading (F1, F13, T4).
- **Robot test:** passed on 2026-11-20 with `startup`, `gyro_turn` and `heading_hold`, in the [increment 2 test report](../../../../docs/test-reports/2026-11-20-increment-2/README.md). First run on 2026-11-13: valid 1.1 s after power-on ([#18](https://github.com/pablot30/open-conqueror/pull/18)).

## Decisions

Only the ones that affect just this unit. The project's are in [docs/decisions](../../../../docs/decisions/README.md).

- 2026-11-12: **No dead band.** Every reading counts, so a slow drift down to 0.5 degrees a second shows up (T4).
- 2026-11-12: **A failed read keeps the last rate** and marks it as a substitute, and a read gives up after 2 ms rather than hold up the frame.
