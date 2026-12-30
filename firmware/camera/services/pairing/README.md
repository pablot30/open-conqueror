# pairing

**Layer:** services. **Version:** in `library.properties`. **Not run on the real board yet.**

The computer and the board prove to each other that they hold the same key, without sending it. The key gets onto the board over USB only. No hardware in it.

| | |
|---|---|
| **Requirements** | S11 |
| **Interface** | `Pairing::ask()`, `Pairing::check()` |
| **Unit tests** | `tests/test_pairing.cpp`, with the usblink unit compiled in (`tests/uses.txt`) |

## How it works

Each side sends a new random number. Each proof is HMAC-SHA256, under the shared key, over who gives it and both numbers. So a recorded proof is useless later, and the board's own proof can't be sent back to it.

## What it doesn't do

It proves who is there when a connection starts. It doesn't protect or hide what follows, so someone who can change traffic on the network could still interfere. Updates don't depend on it, because their signature is checked. **Driving commands will need a proof in every message,** when the board carries them to the UNO.
