# Changelog: ir

What changed in each version of this unit, why, and the robot test behind it. The newest is on top. The rules are in [decision 0012](../../../../docs/decisions/0012-versions-and-a-stable-main.md#update-2026-12-30-changelogs).

## 0.2.0, 2026-12-29

- **What:** key 1 asks for line tracking, once per press.
- **Why:** a mode has to start without a computer (F10).
- **Robot test:** passed on 2026-12-29: key 1 started line tracking, and OK and MODE stopped it ([#135](https://github.com/pablot30/open-conqueror/pull/135)).

## 0.1.0, 2026-11-15

- **What:** the decoder, our remote's key table and driving with the arrows.
- **Why:** driving without a computer, and a stop that doesn't need Wi-Fi (F10, S2).
- **Robot test:** passed on 2026-11-15 with `ir_keys` ([#28](https://github.com/pablot30/open-conqueror/pull/28)), and on 2026-11-20 with `ir_drive`, tracks lifted, in the [increment 2 test report](../../../../docs/test-reports/2026-11-20-increment-2/README.md).

## Decisions

Only the ones that affect just this unit. The project's are in [docs/decisions](../../../../docs/decisions/README.md).

- 2026-12-29: **The MODE button never starts a mode;** modes start from the remote. The maintainer's rule for now (F9).
- 2026-11-15: **A repeat code never arms the robot.** After a stop, a key that is still held can't start it again (S5).
- 2026-11-15: **Letting go of an arrow is a normal stop,** not a link timeout, so it isn't logged as a fault.
