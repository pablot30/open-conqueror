# led

**Layer:** devices. **Version:** in `library.properties`. **Tested on the robot on 2026-11-20,** with `version_and_standby` and `startup` (F5; F15 isn't covered yet), in the [increment 2 test report](../../../../docs/test-reports/2026-11-20-increment-2/README.md).

The status LED, one WS2812 on D4: violet breathing in standby, steady violet while driving, steady green while tracking a line, yellow while avoiding obstacles, blue while following, cyan during a scan, red, green and blue in turn during the self-check, red flashing on a low battery (1 Hz) and faster on a critical one (4 Hz). At most 64 of 255 per colour.

| | |
|---|---|
| **Requirements** | F5 (standby breathing violet), F6 (line tracking green), F7 (obstacle avoidance yellow), F8 (follow blue), F21 (scan cyan), F20 (the self-check and its report), F15 (low battery flashing red) |
| **Interface** | `ledColor(mode, nowMs)`; `ledReport(failed, untested, sinceMs)`, the self-check's report, one flash a second for each part; `led_hw::begin()`, `led_hw::show(color)` in `led_hw.cpp` |
| **Unit tests** | `tests/test_led.cpp`, for the logic. Files ending in `_hw.cpp` use the hardware and only build for the board |
| **Monitors** | None: the LED gives no feedback. |

`led_hw.cpp` is our own driver for a 16 MHz UNO: common libraries allocate memory at run time, which T8 rules out. Interrupts are off for about 30 us per update, and updates are sent only when the colour changes.

Test this unit on its own with `python scripts/dev.py test led`.
