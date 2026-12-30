# server

**Layer:** services. **Version:** in `library.properties`. **Not run on the real board yet.**

Listens on TCP port 7310 for one paired computer at a time. It answers who the board is and takes signed updates.

| | |
|---|---|
| **Requirements** | D3, S11, S12 |
| **Interface** | `begin()`, `reached()` |
| **Unit tests** | None: it needs the board. The [emulator rehearsal](../../../../tests/emulator/camera_update.py) runs it |

Anyone on the same network can open a connection, and learns only that a board is there. They have 5 seconds to prove that they hold the key. The Wi-Fi password, the keys and photos aren't available here, only over USB.
