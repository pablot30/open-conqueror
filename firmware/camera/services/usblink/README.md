# usblink

**Layer:** services. **Version:** in `library.properties`.

The messages between the computer and the camera board: it finds them in the incoming bytes, reads the settings in them and writes some of the answers. They arrive over USB, and some also over the network. No hardware in it. The messages are in the [firmware's README](../../README.md#messages).

| | |
|---|---|
| **Requirements** | D3, S11, S12 |
| **Interface** | `MessageReader`, `requestIn()`, `parseWifi()`, `parseKeys()`, `formatInfo()`, `formatPhotoHeader()` |
| **Unit tests** | `tests/test_usblink.cpp` |

Test this unit on its own with `python scripts/dev.py test usblink`.
