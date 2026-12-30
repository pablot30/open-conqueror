# crypto

**Layer:** hal. **Version:** in `library.properties`. **Not run on the real board yet.**

Message codes, signature checks and random numbers. It only calls mbedTLS and the chip's generator, which come with ESP-IDF.

| | |
|---|---|
| **Requirements** | S11, S12 |
| **Interface** | `crypto.h` |
| **Unit tests** | None: it needs the board. The [emulator rehearsal](../../../../tests/emulator/camera_update.py) runs it, against Python's `cryptography` and `hmac` on the other side |
