# Changelog: servos

What changed in each version of this unit, why, and the robot test behind it. The newest is on top. The rules are in [decision 0012](../../../../docs/decisions/0012-versions-and-a-stable-main.md#update-2026-12-30-changelogs).

## 0.2.0, 2026-11-12

- **What:** moves ramp at a set speed, 100 degrees a second unless the move says otherwise.
- **Why:** moves were abrupt (F14).
- **Robot test:** passed on 2026-11-15 with `camera`; the maintainer found the moves smooth ([#20](https://github.com/pablot30/open-conqueror/pull/20)). Run again on 2026-11-20, in the [increment 2 test report](../../../../docs/test-reports/2026-11-20-increment-2/README.md).

## 0.1.0, 2026-11-12

- **What:** pan and tilt, centred at power-on and then released.
- **Why:** the camera should start facing ahead (F14).
- **Robot test:** passed on 2026-11-13 with `startup` and `camera` ([#18](https://github.com/pablot30/open-conqueror/pull/18)).

## Decisions

Only the ones that affect just this unit. The project's are in [docs/decisions](../../../../docs/decisions/README.md).

- 2026-11-12: **The servos are released half a second after a move,** so they don't hum. They hold by friction ([#18](https://github.com/pablot30/open-conqueror/pull/18)).
- 2026-11-12: **A camera turned by hand may jump at its next move,** because an SG90 can't report its angle. Accepted.
