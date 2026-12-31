# Tests of the whole UNO firmware

These run the real `uno.ino`, with every unit and `hal/board`, on a computer. Only the hardware is simulated: pins, clock, serial port, sensors and watchdog. The units' own tests check each part; these check that the parts are connected, such as that the MODE button really stops the motors in every mode.

Run them with `python scripts/dev.py test uno`. CI runs them on three systems with the rest.

| File | What it is |
|---|---|
| `test_uno.cpp` | The tests. Each one starts in a new process, so it starts from power-on |
| `robot.h`, `robot.cpp` | The simulated robot: what the tests can do to it (send bytes, press a button) and see (the motors' power, the messages) |
| `hardware/` | Stand-ins for the hardware headers that the firmware includes. The motors' pins and timer are plain variables, which `robot.cpp` reads as the motor driver would |
| `firmware.cpp` | Compiles `uno.ino` |

**Adding to them:** a test is a function in `test_uno.cpp`, with its requirement IDs as in the [unit tests](../../testing/README.md), and a line in the list at the end. If a unit gets a new function in a file ending in `_hw.cpp`, add its simulated version to `robot.cpp`; until then the tests don't link.

**What they can't show:** the code in the `_hw.cpp` files, real timing, and overflows that only happen on the UNO, where `int` has 16 bits. The simulated robot's movement is a rough guess, so nothing here says how well the real one drives.
