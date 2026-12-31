# Changelog: pinchange

What changed in each version of this unit, why, and the robot test behind it. The newest is on top. The rules are in [decision 0012](../../../../docs/decisions/0012-versions-and-a-stable-main.md#update-2026-12-30-changelogs).

## 0.1.1, 2026-12-31

- **What:** a comment only: Timer1 is now used by our own servo driver.
- **Why:** the Servo library is gone ([#150](https://github.com/pablot30/open-conqueror/pull/150)).
- **Robot test:** none needed; the code is the same.

## 0.1.0, 2026-11-15

- **What:** the one pin-change interrupt for port B, with a handler for each pin.
- **Why:** the ultrasonic echo (D12) and the IR receiver (D9) both need it, and an interrupt vector can only be defined once.
- **Robot test:** passed on 2026-11-20 under `ultrasonic_ruler` and `ir_drive`, in the [increment 2 test report](../../../../docs/test-reports/2026-11-20-increment-2/README.md). First run on 2026-11-15 ([#27](https://github.com/pablot30/open-conqueror/pull/27), [#28](https://github.com/pablot30/open-conqueror/pull/28)). The ruler was never repeated with the remote in use, as [#28](https://github.com/pablot30/open-conqueror/pull/28) proposed, so nothing is recorded about the two sharing the interrupt at the same moment.

## Decisions

Only the ones that affect just this unit. The project's are in [docs/decisions](../../../../docs/decisions/README.md).

- 2026-11-15: **A unit of its own,** rather than a vector in each device unit, because two units need the same vector.
