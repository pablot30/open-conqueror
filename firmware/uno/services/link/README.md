# link

**Layer:** services. **Version:** in `library.properties`.

The link protocol: parses messages from the computer and builds messages to it. See the protocol in [firmware/README.md](../../../README.md#protocol).

| | |
|---|---|
| **Requirements** | D4 (version message), F3 and F4 (drive and stop messages), F14 (camera message with optional speed), F19 (move message, protocol 9), F6 (line tracking message, protocol 10), T5 (calibration request), D2 (bootloader request, protocol 11) |
| **Interface** | `Parser::feed(c)` returns a `Command`; `MessageWriter` builds `{type,field,...}`. A move message `{M,id,kind,value,speed}` becomes a `MoveRequest` from the motion unit, checked with its `moveRequestValid()`, so the limits live in one place. `uno.ino` hands it to the mover and writes the result message `{R,id,result,turned}` |
| **Unit tests** | `tests/test_link.cpp`, and `tests/commands.txt`, a list of commands and their outcomes that is also part of the protocol check (`dev.py protocol`), with the motion, line and linefollow units compiled in (`tests/uses.txt`) for the limits of moves and line tracking |
| **Monitors** | None. The link timeout is the safety supervisor's (`link timeout` in diagnostics) |

Test this unit on its own with `python scripts/dev.py test link`.
