# Changelog: safety

What changed in each version of this unit, why, and the robot test behind it. The newest is on top. The rules are in [decision 0012](../../../../docs/decisions/0012-versions-and-a-stable-main.md#update-2026-12-30-changelogs).

## 0.2.0, 2026-11-15

- **What:** `setTrim()`, a small correction that heading hold may add to one track and take from the other, and `commandedLeft()` and `commandedRight()`.
- **Why:** heading hold (F1) has to correct the tracks, and only this unit may set the motors.
- **Robot test:** passed on 2026-11-20: `stops`, `mode_button`, `directions` and `heading_hold`, in the [increment 2 test report](../../../../docs/test-reports/2026-11-20-increment-2/README.md).

## 0.1.0, 2026-11-12

- **What:** the safety supervisor, renamed from `DriveControl` without a change in behaviour: arming, stops that hold, the link timeout and the battery cutoff.
- **Why:** the first version as a unit of its own, when the repo was split into units (decisions 0007 and 0008).
- **Robot test:** passed on 2026-11-12: `stops`, `mode_button` and `directions`, in the [increment 1 test report](../../../../docs/test-reports/2026-11-12-increment-1/README.md). Not covered: the battery cutoff (S9) and a watchdog reset (S4).

## Decisions

Only the ones that affect just this unit. The project's are in [docs/decisions](../../../../docs/decisions/README.md).

- 2026-11-15: **The trim is not a command.** It works only while driving, the supervisor limits it to 6% itself, and it can't refresh the link timeout (S3), arm the robot or restart it after a stop (S1, S5).
- 2026-11-09: **A stop holds until a neutral command.** On the first flash, resent drive commands undid a MODE press within 0.1 s ([notebook](../../../../docs/notebook/2026-11-09-first-flash-of-our-firmware.md), [#3](https://github.com/pablot30/open-conqueror/pull/3)). This is from before the unit had a version.
