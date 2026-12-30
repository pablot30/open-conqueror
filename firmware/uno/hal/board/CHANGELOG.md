# Changelog: board

What changed in each version of this unit, why, and the robot test behind it. The newest is on top. The rules are in [decision 0012](../../../../docs/decisions/0012-versions-and-a-stable-main.md#update-2026-12-30-changelogs).

## 0.1.0, 2026-11-12

- **What:** the motor driver, battery divider and MODE button pins, moved from `src/hal/` without a change in behaviour. It no longer depends on a service.
- **Why:** the first version as a unit of its own, when the repo was split into units (decisions 0007 and 0008).
- **Robot test:** passed on 2026-11-12: `directions`, `stops` and `mode_button`, in the [increment 1 test report](../../../../docs/test-reports/2026-11-12-increment-1/README.md). Run again on 2026-11-20, in the [increment 2 test report](../../../../docs/test-reports/2026-11-20-increment-2/README.md).

## Decisions

Only the ones that affect just this unit. The project's are in [docs/decisions](../../../../docs/decisions/README.md).

None recorded yet.
