# Changelog: diagnostics

What changed in each version of this unit, why, and the robot test behind it. The newest is on top. The rules are in [decision 0012](../../../../docs/decisions/0012-versions-and-a-stable-main.md#update-2026-12-30-changelogs).

## 0.4.0, 2026-11-15

- **What:** the reaction `kInhibitHeadingHold` on `gyro comms`.
- **Why:** heading hold must not steer with a gyro that has failed.
- **Robot test:** `health` passed on 2026-11-20 with every event passed, in the [increment 2 test report](../../../../docs/test-reports/2026-11-20-increment-2/README.md). No robot test makes the gyro fail, so the reaction itself is covered only by unit tests.

## 0.3.0, 2026-11-15

- **What:** the event `ultrasonic echo` and the reaction `kInhibitRanging`.
- **Why:** a missing echo has to count as a fault, not as 150 cm.
- **Robot test:** `health` passed with 0.4.0. A run of this version alone isn't recorded.

## 0.2.0, 2026-11-12

- **What:** the event `gyro comms`.
- **Why:** the gyro is the first sensor on I2C, and a read can fail.
- **Robot test:** passed on 2026-11-13: all four events of that version read *passed* ([#18](https://github.com/pablot30/open-conqueror/pull/18)).

## 0.1.0, 2026-11-12

- **What:** the first iteration: monitors, events that debounce, reactions and signal status (architecture A5).
- **Why:** every device of increment 2 needs to say whether its reading can be trusted.
- **Robot test:** passed on 2026-11-13 with `health`, firmware `9c82d3b`. The log is in the maintainer's private archive.

## Decisions

Only the ones that affect just this unit. The project's are in [docs/decisions](../../../../docs/decisions/README.md).

- 2026-11-12: **Reactions stay on while a confirmed fault heals,** not only while it has failed: the more careful choice ([#17](https://github.com/pablot30/open-conqueror/pull/17)).
- 2026-11-12: **An event is *not tested* until its first pass is confirmed,** so a signal reads *init* at power-on, not *substitute* ([#17](https://github.com/pablot30/open-conqueror/pull/17)).
