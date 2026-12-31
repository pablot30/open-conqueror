# gyro

**Layer:** devices. **Version:** in `library.properties`. **Version 0.1.0 was tested on the robot on 2026-11-20,** with `startup`, `gyro_turn` and `heading_hold`, in the [increment 2 test report](../../../../docs/test-reports/2026-11-20-increment-2/README.md). Version 0.2.0, with its own I2C driver, passed on 2026-12-31 ([#143](https://github.com/pablot30/open-conqueror/pull/143)).

Turn rate and heading from the MPU6050's Z axis. Calibrates its zero rate over the first second at power-on, starting again if the robot moves, then integrates the heading every frame.

| | |
|---|---|
| **Requirements** | F13 (calibration at power-on), T6 (ready in under 3 s), T4 (no dead band: drift down to 0.5 degrees/s shows up), F1 (heading for heading hold, increment 2 part 3) |
| **Interface** | `HeadingGyro`: `update(raw)`, `missedFrame()`, `calibrated()`, `rateCdps()`, `headingCdeg()`; `gyro_hw::begin()`, `gyro_hw::readZ(raw)` in `gyro_hw.cpp` |
| **Unit tests** | `tests/test_gyro.cpp`, for the logic. Files ending in `_hw.cpp` use the hardware and only build for the board |
| **Monitors** | `gyro comms` in diagnostics: the chip answers on I2C. A transfer gives up after 1 ms instead of hanging the frame. The signal is *init* until calibrated |

## Our own I2C driver

`gyro_hw.cpp` talks to the ATmega328P's I2C hardware directly, instead of through Arduino's Wire library (#139). Wire brings interrupts, a slave mode and five buffers, and we only write three registers at power-on and read two bytes a frame. Without it, the firmware is 1,906 bytes of flash and 214 bytes of RAM smaller (measured in builds on 2026-12-30).

- **It waits for each read,** about 0.13 ms (calculated at 400 kHz), as Wire did. The rate then belongs to the frame that uses it. An interrupt would free that time, but heading hold and turns would steer on a rate one frame old.
- **The wait is limited.** The whole transfer shares one budget of 1 ms, well inside T2's 5 ms. Wire's limit was 2 ms for each wait.
- **It frees a stuck bus.** If the UNO resets in the middle of a read, the gyro can hold the data line low. The driver clocks it free at power-on and after a transfer that runs out of time. Wire doesn't do this.

Registers from InvenSense's public MPU-6000/MPU-6050 register map. Whether a left turn reads positive depends on how the board is mounted; `tests/robot/gyro_turn.py` checks it.

Test this unit on its own with `python scripts/dev.py test gyro`.
