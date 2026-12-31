# Changelog: gyro

What changed in each version of this unit, why, and the robot test behind it. The newest is on top. The rules are in [decision 0012](../../../../docs/decisions/0012-versions-and-a-stable-main.md#update-2026-12-30-changelogs).

## 0.2.0, 2026-12-31

- **What:** our own I2C driver instead of Arduino's Wire library. A whole transfer gives up after 1 ms, and a bus that a reset left stuck is freed. The interface is the same.
- **Why:** the gyro was the only user of Wire, which cost 1.9 KB of flash and 214 bytes of RAM more (T8).
- **Robot test:** passed on 2026-12-31 with `startup`, `health`, `gyro_turn`, `moves` and `heading_hold` ([#143](https://github.com/pablot30/open-conqueror/pull/143)). Quarter turns by hand read +88.8 and -87.7 degrees, and the longest frame took 2.1 ms. One distance failed: 1.89 m forward where `heading_hold` asks for 2 m, which is about speed. The turns ran on a rug only. Freeing a stuck bus has only run in a simulator.

## 0.1.0, 2026-11-12

- **What:** turn rate and heading from the MPU6050, with a calibration at power-on.
- **Why:** driving straight and turning by an angle need a heading (F1, F13, T4).
- **Robot test:** passed on 2026-11-20 with `startup`, `gyro_turn` and `heading_hold`, in the [increment 2 test report](../../../../docs/test-reports/2026-11-20-increment-2/README.md). First run on 2026-11-13: valid 1.1 s after power-on ([#18](https://github.com/pablot30/open-conqueror/pull/18)).

## Decisions

Only the ones that affect just this unit. The project's are in [docs/decisions](../../../../docs/decisions/README.md).

- 2026-11-12: **No dead band.** Every reading counts, so a slow drift down to 0.5 degrees a second shows up (T4).
- 2026-11-12: **A failed read keeps the last rate** and marks it as a substitute, and a read gives up after 2 ms rather than hold up the frame. Since 0.2.0, after 1 ms.
- 2026-12-30: **The driver waits for each transfer,** about 0.1 ms, instead of using an interrupt, so heading hold and turns steer on this frame's rate and not the last one's ([#143](https://github.com/pablot30/open-conqueror/pull/143)).
- 2026-12-31: **The maintainer kept the wait,** and left the interrupt open for when more devices share the bus or the frame gets much shorter. The [README](README.md#waiting-or-an-interrupt) compares the two.
