# servos

**Layer:** devices. **Version:** in `library.properties`. **Tested on the robot:** 0.2.0 on 2026-11-20, with `startup` and `camera`, in the [increment 2 test report](../../../../docs/test-reports/2026-11-20-increment-2/README.md). 0.3.0, with our own driver, on 2026-12-31, with `camera` ([#150](https://github.com/pablot30/open-conqueror/pull/150)).

The camera's pan (D10) and tilt (D11) servos. Centred at power-on. Moves ramp: each 10 ms frame the angle steps towards the target at a set speed (100 degrees a second unless a move says otherwise; speed 0 jumps, and so does anything above 18,000, to keep the sums in 16 bits). Half a second after both servos arrive they are released, so they don't hum or jitter; they hold by friction.

An SG90 can't report its position, so the ramp counts its own angle in hundredths of a degree, and assumes the camera is at the centre at power-on (it sends the servos there first). If someone turns the camera by hand while it's released, the next move starts from the wrong angle and the camera may jump at first.

| | |
|---|---|
| **Requirements** | F14 (centre at power-on, move at a set speed) |
| **Interface** | `ServoRamp`: `setTarget(pan, tilt, speedDps)`, `update(frame)` (says write, release or nothing), `pan()`, `tilt()`; `servos_hw::move(pan, tilt)`, `servos_hw::release()` in `servos_hw.cpp` |
| **Unit tests** | `tests/test_servos.cpp`, for the logic. Files ending in `_hw.cpp` use the hardware and only build for the board |
| **Monitors** | None: an SG90 gives no feedback. |

`servos_hw.cpp` is our own driver, in place of the Arduino Servo library, which serves up to twelve servos on any pins. With the 16-bit ramp it saves 1.2 KB of flash and 48 bytes of RAM (#148).

- **Timer1 is taken.** It counts in 0.5 µs steps, and its compare interrupt sets both pins, one after the other, every 20 ms.
- **Pulses are the library's:** 544 µs at 0 degrees to 2400 µs at 180, so an angle means what it did.
- **A late interrupt doesn't shorten a pulse.** Sending the LED's colour holds interrupts back by about 30 µs, so each pulse is timed from when it really started. One can still end late, by up to that much, as with the library.

At 90 degrees the camera looks straight ahead left and right, but on our robot the tilt points up (#195).

Test this unit on its own with `python scripts/dev.py test servos`.
