# updater

**Layer:** services. **Version:** in `library.properties`. **Not run on the real board yet.**

Decides whether an update may be installed, and whether a new version may stay. No hardware in it: flash, keys and hashes come in through `UpdatePort`.

| | |
|---|---|
| **Requirements** | D3, S12 |
| **Interface** | `Updater::begin()`, `add()`, `finish()`; `Trial::update()` |
| **Unit tests** | `tests/test_updater.cpp` |
| **Package format** | At the top of `src/updater.h` |

Test this unit on its own with `python scripts/dev.py test updater`.

## How an update is protected

- **The signature is checked before anything is written.** It covers the header, which holds the firmware's length and SHA-256. The firmware itself is checked before it can start.
- **An older update is refused over Wi-Fi.** Each has a number, the time it was signed. Going back to an older version needs USB.
- **A new version starts on trial.** It stays once the paired computer has reached it, because that shows the next update can arrive too. If nobody reaches it within 3 minutes, or it restarts first, the version before comes back.
- **USB is always open.** Whoever holds the board and a cable can flash anything. We burn no eFuses, so nobody gets locked out of their own robot.

## Choices

| Choice | Why |
|---|---|
| ECDSA on the curve P-256 | It's in mbedTLS, which ESP-IDF already includes. The [research](../../../../docs/research/2026-11-08-security-and-wireless-updates.md) preferred Ed25519, when we expected to use Arduino; in ESP-IDF 5.5 that would add a library |
| The public key is stored when pairing, not built in | Everyone can use their own key without changing the code, and the repo holds no key |
| The computer sends the update | The research preferred that the board fetches it. Then the computer would need an open port, which firewalls block |
