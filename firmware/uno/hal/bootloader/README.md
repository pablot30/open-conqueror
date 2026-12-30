# bootloader

**Layer:** hal. **Version:** in `library.properties`. **Not run on the robot yet.** Checked in simavr with the factory bootloader on 2026-12-30.

Restarts the UNO into its factory bootloader when asked, so new firmware can be written over the serial link without a reset wire. That's what the camera board needs to flash the UNO over Wi-Fi.

| | |
|---|---|
| **Requirements** | D2 (updating the UNO over Wi-Fi), SG3 (the robot doesn't move while it's flashed) |
| **Interface** | `known()`: whether this chip has the bootloader we can enter. `enter()`: restarts into it and never returns. `uno.ino` calls them for the message `{U,328}`, and refuses while the robot drives |
| **Unit tests** | None: it needs the real chip. The robot test `bootloader` covers it. The message is tested in `link`, and when the firmware accepts it in the [tests of the whole firmware](../../tests/README.md) |
| **Monitors** | None |

## How it works

The factory bootloader, Optiboot 4.4, looks at why the chip was reset. After anything but an external reset it starts the firmware at once, and no wire on the robot can make that external reset.

1. `enter()` leaves a mark in RAM that survives a reset, and lets the watchdog reset the chip. The reset puts every pin back to an input, so the motor driver's own pull-downs keep it in standby.
2. The bootloader sees a watchdog reset and starts the firmware, as always.
3. Before any of its own setup, the firmware finds the mark, clears it and jumps into the bootloader, just past the check.
4. The bootloader blinks for about 0.4 s, then listens at 115200 baud. After about a second of silence it restarts the chip, and the firmware starts normally.

**Stay silent during the blinking.** The chip can hold only a few bytes until then, so a call can lose half of itself, and the bootloader gives up when a command doesn't end as it should. `conq` waits 0.7 s before it calls. The times come from the simulation.

`known()` compares the bootloader's first instructions and version with the ones we know, so an UNO with another bootloader refuses the request instead of jumping to the wrong place. The bootloader on our robot matches the copy in the `arduino:avr` 1.8.8 core ([notes](../../../../docs/notebook/2026-11-04-backing-up-the-uno.md)).

## What it doesn't do

It doesn't write anything. If the firmware is broken it can't hear the request, and then the USB cable or the UNO's RESET button is the way in.

If this turns out not to work on the robot, plan B is to [replace the bootloader once](../../../../docs/hardware/replacing-the-uno-bootloader.md).
