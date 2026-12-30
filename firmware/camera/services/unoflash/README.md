# unoflash

**Layer:** services. **Version:** in `library.properties`. **Not run on a board yet, and nothing calls it yet.** Rehearsed in simavr on 2026-12-30.

Writes new firmware to the UNO over the serial link between the boards, so it can be updated over Wi-Fi without a cable. If the update is interrupted, calling it again with the same image finishes it. No hardware in it: the serial line and the clock come in through `UnoPort`.

| | |
|---|---|
| **Requirements** | D2 (updating the UNO over Wi-Fi) |
| **Interface** | `updateUno()`, which takes several seconds, so it needs its own task. `FlashResult` says how it ended, and whether anything was written |
| **Unit tests** | `tests/test_unoflash.cpp`: the power fails, a byte gets lost or an answer gets lost at every point of an update |

Test this unit on its own with `python scripts/dev.py test unoflash`.

## How it works

1. It asks the UNO's firmware for the bootloader with `{U,328}` ([#155](https://github.com/pablot30/open-conqueror/pull/155)). The UNO refuses while it drives. If nothing answers, it calls the bootloader directly, in case an earlier update was interrupted.
2. It checks the chip and the bootloader, and writes nothing if they aren't the ones we know.
3. It replaces the first page with a placeholder that sends every start back into the bootloader. Then it writes every other page, and the real first page last. This is the write order of [N2](../../../../docs/novelties/N2-a-half-written-image-never-runs.md). Each page is read back.
4. If the bootloader misses a byte, it waits about 1 s and restarts, perhaps with a page already erased. So `unoflash` sends filler bytes until the bootloader answers, and writes that page again. The length in a write command is sent twice, in place of a byte the bootloader ignores, so that losing part of it can't end the command early.

It never writes the bootloader's own area, from 0x7E00 on.

## The gap that remains

If the power fails while the first page itself is being replaced, once at the start and once at the end, nothing on the UNO can answer. `updateUno()` then returns `kNoAnswer`, and a person has to flash the UNO over USB. The bootloader erases that page before its data arrives, so each gap lasts about 16 ms, estimated from the baud rate and the chip's write time. A byte that arrives changed or twice, or several lost together, can open the same gap without a power cut, if it happens during those writes. What the UNO does until then is undefined, so **the robot must stand still on the floor with nothing in its way during an update**.

## The rehearsal

This code updated our real UNO firmware, through the factory bootloader, in simavr on a computer. The firmware was [#155](https://github.com/pablot30/open-conqueror/pull/155)'s, and the power failed at a different moment each time.

| | |
|---|---|
| Updates without a power cut | 4, each complete in 5.4 s |
| Updates with one power cut | 100 |
| Finished by calling it again, with the whole flash correct and the new firmware answering | 93 |
| Ended in the gap above, and reported it | 7 |
| Any other ending | 0 |

Losing one byte of the two first-page writes was tried too: 12 positions, among them each byte of the command itself, and every update finished without help.

The moments weren't spread evenly: two in five were aimed at the gaps. The simulator isn't in the repo, so CI doesn't repeat this. The unit tests do run there, against a simpler model of the bootloader.

## Before it runs on the robot

- The calling code must remember, across a power cut, that an update is under way, and keep the image until it's done.
- It must check that the image is signed and includes the `{U,328}` request. Without it, the next update needs a cable.
- The timing constants at the top of `unoflash.cpp` come from the simulator. The robot check of #155 measures the real ones.
