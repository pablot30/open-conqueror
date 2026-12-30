# unoline

**Layer:** hal. **Version:** in `library.properties`. **Not run on the real board yet.**

The serial line to the UNO: 9600 baud, sending on GPIO40 and receiving on GPIO3 ([camera board](../../../../docs/hardware/camera-board.md#hardware), from the schematic). The UNO only hears it with the Upload-Cam switch on Cam.

| | |
|---|---|
| **Requirements** | F18, S1 |
| **Interface** | `unoline::begin()`, `write()`, `stopRobot()`, `read()` |
| **Unit tests** | None: it needs the board. The [emulator rehearsal](../../../../tests/emulator/robot_bridge.py) runs it, without real baud rates or voltages |
