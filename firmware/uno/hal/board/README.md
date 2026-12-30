# board

**Layer:** hal. **Version:** in `library.properties`.

The only code that touches the UNO's pins: motor driver pins, the battery divider and the MODE button. Pin numbers come from [the pin map](../../../../docs/hardware/pin-map.md).

| | |
|---|---|
| **Requirements** | S4 (motors off through a reset, with the driver's pull-downs), S5 (driver in standby at power-on) |
| **Interface** | `init()`, `setMotors(enabled, left, right)`, `readAdc(channel)`, `readBatteryAdc()`, `modeButtonPressed()` |
| **Unit tests** | None of its own. The [whole-firmware tests](../../tests/README.md) run `board.cpp` on simulated registers. `adc_hw.cpp` only builds for the board |
| **Monitors** | None. The battery reading it takes is monitored by the battery unit's `battery sensor` |

It sets the UNO's registers directly. The Arduino core's `digitalWrite()` and the rest look each pin up in tables while the robot runs, and cost about 600 bytes of flash more across the firmware.

Test it with `python scripts/dev.py test uno`.
