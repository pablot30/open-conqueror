# Changelog: led

What changed in each version of this unit, why, and the robot test behind it. The newest is on top. The rules are in [decision 0012](../../../../docs/decisions/0012-versions-and-a-stable-main.md#update-2026-12-30-changelogs).

## 0.2.0, 2026-12-29

- **What:** steady green while tracking a line.
- **Why:** the robot should show that it is driving by itself (F6).
- **Robot test:** the line tracking checks of 2026-12-29 ran with it ([#135](https://github.com/pablot30/open-conqueror/pull/135)), but nobody recorded whether the light was green.

## 0.1.0, 2026-11-12

- **What:** violet breathing in standby, steady violet while driving, and red flashing on a low battery, with our own LED driver.
- **Why:** the robot's state should be visible without a computer (F5, F15).
- **Robot test:** F5 passed on 2026-11-13 ([#18](https://github.com/pablot30/open-conqueror/pull/18)) and on 2026-11-20 with `startup`, in the [increment 2 test report](../../../../docs/test-reports/2026-11-20-increment-2/README.md). F15 isn't covered: it needs a bench supply.

## Decisions

Only the ones that affect just this unit. The project's are in [docs/decisions](../../../../docs/decisions/README.md).

- 2026-11-12: **Our own WS2812 driver,** because the common libraries allocate memory at run time, which T8 rules out.
- 2026-11-12: **At most 64 of 255 for each colour,** to spare the 5 V supply ([#18](https://github.com/pablot30/open-conqueror/pull/18)).
