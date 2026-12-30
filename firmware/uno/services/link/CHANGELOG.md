# Changelog: link

What changed in each version of this unit, why, and the robot test behind it. The newest is on top. The rules are in [decision 0012](../../../../docs/decisions/0012-versions-and-a-stable-main.md#update-2026-12-30-changelogs).

## 0.6.0, 2026-12-30

- **What:** the message `{U,328}`, the request to restart into the bootloader. Protocol 11.
- **Why:** a programmer on the serial line can replace the firmware without the reset wire (D2).
- **Robot test:** not yet: `bootloader`, over USB ([#155](https://github.com/pablot30/open-conqueror/pull/155)).

## 0.5.0, 2026-12-29

- **What:** the messages `{L,id,speed}` (line tracking) and `{C}` (calibration). Protocol 10.
- **Why:** the computer starts line tracking and reads its calibration (F6, T5).
- **Robot test:** passed on 2026-12-29 with `line_tracking`, over Wi-Fi ([#135](https://github.com/pablot30/open-conqueror/pull/135)).

## 0.4.0, 2026-12-17

- **What:** the move message `{M,id,kind,value,speed}`, checked with the motion unit's own limits. Protocol 9.
- **Why:** moves by angle and time (F19).
- **Robot test:** passed on 2026-12-29 with `moves` and `stops`, over USB ([#97](https://github.com/pablot30/open-conqueror/pull/97)).

## 0.3.0, 2026-11-12

- **What:** an optional speed in the camera message. Protocol 4. Protocols 5 to 8 changed messages that `uno.ino` builds, not this unit.
- **Why:** camera moves were abrupt (F14).
- **Robot test:** passed on 2026-11-15 with `camera` ([#20](https://github.com/pablot30/open-conqueror/pull/20)), and on 2026-11-20 with every test of increment 2, in the [increment 2 test report](../../../../docs/test-reports/2026-11-20-increment-2/README.md).

## 0.2.0, 2026-11-12

- **What:** the camera message `{P,pan,tilt}`.
- **Why:** the camera's move at power-on was too small to see, so its direction couldn't be checked by eye.
- **Robot test:** passed on 2026-11-13 with `camera`; the maintainer confirmed the directions ([#18](https://github.com/pablot30/open-conqueror/pull/18)).

## 0.1.0, 2026-11-12

- **What:** the parser and the message writer, moved from `core/protocol` without a change in behaviour.
- **Why:** the first version as a unit of its own, when the repo was split into units (decisions 0007 and 0008).
- **Robot test:** passed on 2026-11-12 with every test of increment 1, in the [increment 1 test report](../../../../docs/test-reports/2026-11-12-increment-1/README.md).

## Decisions

Only the ones that affect just this unit. The project's are in [docs/decisions](../../../../docs/decisions/README.md).

- 2026-12-17: **A move's limits live in the motion unit.** The parser calls `moveRequestValid()`, so they can't differ between the two.
