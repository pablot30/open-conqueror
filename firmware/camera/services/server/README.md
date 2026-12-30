# server

**Layer:** services. **Version:** in `library.properties`. **Not run on the real board yet.**

Listens on TCP port 7310 for one paired computer at a time. It answers who the board is, takes signed updates, and carries messages to and from the UNO.

| | |
|---|---|
| **Requirements** | D3, F18, S11, S12 |
| **Interface** | `begin()`, `reached()` |
| **Unit tests** | None: it needs the board. Two emulator rehearsals run it: [updates](../../../../tests/emulator/camera_update.py) and [driving](../../../../tests/emulator/robot_bridge.py) |

Anyone on the same network can open a connection, and learns only that a board is there. They have 5 seconds to prove that they hold the key. The Wi-Fi password, the keys and photos aren't available here, only over USB.
