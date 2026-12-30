# bridge

**Layer:** services. **Version:** in `library.properties`. **Not run on the real board yet.**

Carries messages between the paired computer and the UNO, and stops the robot when the computer goes away. It doesn't decide what the motors do: the UNO's `safety` unit does, as always. No hardware in it: the network and the serial line come in through `BridgePort`.

| | |
|---|---|
| **Requirements** | F18, S1, S3, S11 |
| **Interface** | `Bridge::fromComputer()`, `fromUno()`, `update()` |
| **Unit tests** | `tests/test_bridge.cpp`, with pairing and usblink compiled in (`tests/uses.txt`) |
| **Message format** | At the top of `src/bridge.h` |

## How a message is protected

Pairing gives each connection two new keys, one per direction. Every message carries a proof made with its key, its number and its text. A message that is invented, changed, repeated, left out or sent back where it came from has a wrong proof, and that ends the connection.

**A proof can't show that a message is late.** Someone on the network could hold back "drive" and let it go when you no longer expect it, and a bad Wi-Fi link does the same by accident. So the board sends a numbered beat 10 times a second, and every message from the computer names the last beat it heard. The board drops commands whose beat is more than 400 ms old. A stop always goes through.

Messages can be read by others on the network. They hold nothing secret.

## When the robot stops

| What happens | What stops it |
|---|---|
| The connection closes, or a proof is wrong | The board sends `{S}` at once |
| The computer goes silent, with the connection open | The UNO, 300 ms after the last command (S3). After 1 s the board also sends `{S}`, which ends modes that need no computer |
| The board freezes or loses power | The UNO, 300 ms after the last command (S3) |
| The board starts again | It sends `{S}` first |

Every one of these stops holds until a neutral `{D,0,0}`.

**What this doesn't cover:** a mode started with the IR remote needs no computer. If the board freezes or dies while one runs, the robot carries on, and the remote and the MODE button stop it.

## Limits

- The serial line is slow, so a command that would wait more than 50 ms for it is dropped, and `conq` reports how many (`late`). A stop is always sent, after the bytes already waiting.
- `{U,...}` isn't passed on. It makes the UNO listen for new firmware on this same line, and only the board itself will ask for that.
