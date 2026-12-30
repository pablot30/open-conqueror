# Changelog: scheduler

What changed in each version of this unit, why, and the robot test behind it. The newest is on top. The rules are in [decision 0012](../../../../docs/decisions/0012-versions-and-a-stable-main.md#update-2026-12-30-changelogs).

## 0.1.0, 2026-11-12

- **What:** the 10 ms frame, the time each frame takes, and a count of skipped frames.
- **Why:** increment 2 adds five devices, and they need a fixed frame (T1) that nothing blocks (T2).
- **Robot test:** passed on 2026-11-20 with `health`, in the [increment 2 test report](../../../../docs/test-reports/2026-11-20-increment-2/README.md). The longest frame was 1.7 ms on 2026-11-15 ([#20](https://github.com/pablot30/open-conqueror/pull/20)).

## Decisions

Only the ones that affect just this unit. The project's are in [docs/decisions](../../../../docs/decisions/README.md).

- 2026-11-12: **Missed frames are skipped and counted,** never run late in a burst (T2).
