# slots

**Layer:** hal. **Version:** in `library.properties`. **Not run on the real board yet.**

The two places for this firmware in flash. One runs while an update is written to the other, and ESP-IDF's bootloader goes back if a new version isn't confirmed.

| | |
|---|---|
| **Requirements** | D3 |
| **Interface** | `SlotWriter`, `slots::running()`, `onTrial()`, `keep()`, `goBack()` |
| **Unit tests** | None: it needs the board. The [emulator rehearsal](../../../../tests/emulator/camera_update.py) runs it |
