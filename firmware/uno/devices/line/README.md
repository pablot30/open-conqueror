# line

**Layer:** devices. **Version:** in `library.properties`. **Tested on the robot** on 2026-12-29, on the kit's printed mat: with its calibration sweep, the floor read 40 to 47 and the line 772 to 826 (left, middle and right sensors, of 1023), and the stored calibration was the same after a power cycle (T5). Not tested on a second floor yet.

The three line sensors (left A2, middle A1, right A0). Reads them, gives each its own calibration, says where a dark line is, and keeps the calibration in EEPROM.

| | |
|---|---|
| **Requirements** | F6 (follow a dark line), T5 (a calibration for each sensor, stored on the robot), S8 (the floor check), F20 (the self-check's reading) |
| **Interface** | `LineSweep::add()` collects each sensor's lowest and highest reading; `lineCalibrationValid()`; `locateLine()` returns a `LinePosition`; `FloorWatch::update()` says when the floor is gone; `line_hw::read()`, `readPulledUp()` for the self-check, `load()`, `store()`, and `update()` once a frame |
| **Unit tests** | `tests/test_line.cpp`. Files ending in `_hw.cpp` use the hardware and only build for the board |
| **Monitors** | None yet. A sensor without at least 150 counts between floor and line fails the calibration |

## How it works

- **Darkness.** Each reading becomes 0 to 100% between that sensor's own floor and line. On our robot the right sensor reads about 100 counts low on every surface ([measured](../../../../docs/notebook/2026-11-06-first-sensor-readings.md)), and this removes it.
- **Position.** The average of the three places, weighted by darkness, in tenths of a millimetre, positive to the robot's left. The sensors are about 13 mm apart (measured by the maintainer on 2026-12-29).
- **All dark** means no floor, or a line across the path. The caller decides by how long it lasts.
- **No floor (S8).** `FloorWatch` wants all three sensors at three quarters of the way from floor to line or darker, for 0.03 s. The limit stays between 650 and 900 counts, whatever the calibration. Lifted, our sensors read 956 to 1008, and our table about 470 ([measured](../../../../docs/notebook/2026-11-06-first-sensor-readings.md)). Lifted only 2 to 4 cm above a light table, they read 706, 688 and 771 (measured on 2026-12-31), which the first limit, nine tenths, missed. The time is short because the sensors are only about 6 cm ahead of the middle of the tracks.
- **Storage.** 14 bytes at the start of EEPROM: a layout version, six values and a CRC-8. A byte takes 3.4 ms to write, so `update()` starts at most one a frame (T2). If power goes during the write, the CRC rejects the record.

Test this unit on its own with `python scripts/dev.py test line`.
