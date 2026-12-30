# usblink

**Layer:** services. **Version:** in `library.properties`.

The messages between the computer and the camera board over USB: it finds the requests in the incoming bytes and writes the answers. No hardware in it. The messages are in the [firmware's README](../../README.md#messages).

| | |
|---|---|
| **Requirements** | None yet. It's the first step towards F12 and D3 |
| **Interface** | `RequestReader::push()`, `formatInfo()`, `formatPhotoHeader()` |
| **Unit tests** | `tests/test_usblink.cpp` |

Test this unit on its own with `python scripts/dev.py test usblink`.
