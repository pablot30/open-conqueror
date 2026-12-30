# settings

**Layer:** hal. **Version:** in `library.properties`. **Not run on the real board yet.**

Keeps the Wi-Fi password, the keys and the installed update's number in the flash's NVS partition.

| | |
|---|---|
| **Requirements** | S11, S12 |
| **Interface** | `settings.h` |
| **Unit tests** | None: it needs the board. The [emulator rehearsal](../../../../tests/emulator/camera_update.py) runs it |

**It isn't encrypted.** Whoever holds the board and a USB cable can read the Wi-Fi password. Encrypting it would mean burning an eFuse, which can't be undone.
