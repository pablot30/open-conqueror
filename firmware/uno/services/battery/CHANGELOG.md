# Changelog: battery

What changed in each version of this unit, why, and the robot test behind it. The newest is on top. The rules are in [decision 0012](../../../../docs/decisions/0012-versions-and-a-stable-main.md#update-2026-12-30-changelogs).

## 0.2.0, 2026-11-12

- **What:** `batteryReadingPlausible()`, which says whether a raw reading makes sense: 1 V to 10 V at Vin.
- **Why:** diagnostics needs a monitor for the reading, because without one the cutoff (S9) can't work.
- **Robot test:** passed on 2026-11-20 with `health`, in the [increment 2 test report](../../../../docs/test-reports/2026-11-20-increment-2/README.md). The reading was 0.4% low against a multimeter ([notebook](../../../../docs/notebook/2026-11-20-battery-and-ultrasonic-measurements.md)). Not covered: the low and critical thresholds, which need a bench supply.

## 0.1.0, 2026-11-12

- **What:** the battery filter, its levels and the motor voltage limit (S9, S10), moved from `core/battery` without a change in behaviour.
- **Why:** the first version as a unit of its own, when the repo was split into units (decisions 0007 and 0008).
- **Robot test:** the voltage limit (S10) passed on 2026-11-12 with `directions`, in the [increment 1 test report](../../../../docs/test-reports/2026-11-12-increment-1/README.md). The thresholds weren't covered.

## Decisions

Only the ones that affect just this unit. The project's are in [docs/decisions](../../../../docs/decisions/README.md).

- 2026-11-12: **USB power alone counts as plausible** (about 4.4 V at Vin with main power off). Only an open or shorted divider doesn't.
