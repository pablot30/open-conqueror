# network

**Layer:** devices. **Version:** in `library.properties`. **Not run on the real board yet.**

Joins one Wi-Fi network, and joins again 2 seconds after losing it.

| | |
|---|---|
| **Requirements** | F16, S11 |
| **Interface** | `begin()`, `join()`, `format()` |
| **Unit tests** | None. **The Wi-Fi part has only been compiled:** the emulator has no Wi-Fi, so a simulated network port replaces it there |

It accepts WPA2 and WPA3, and refuses networks without a password. The chip only has 2.4 GHz. Power saving is off, because it delays messages.

It can't open a network of its own yet, which F16 also asks for.
