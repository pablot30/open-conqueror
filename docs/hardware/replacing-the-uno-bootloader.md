# Replacing the UNO's bootloader

**This is plan B, prepared and never run on the robot.** We only need it if the [restart into the factory bootloader](../../firmware/uno/hal/bootloader/README.md) turns out not to work. The factory bootloader, Optiboot 4.4, normally ignores requests from the running firmware. Optiboot 8.3 accepts them by design, and fits in the same 512 bytes.

**Don't start without the maintainer's yes at that moment.** This is the one flashing job a USB cable can't repair: if it stops halfway, the UNO needs the programmer again.

## The new bootloader

Built on 2026-12-30 from [Optiboot](https://github.com/Optiboot/optiboot) commit `e363ecbe2b6542b5db5b4209589f274c87d833a7`, with avr-gcc 7.3.0:

```
cd optiboot/bootloaders/optiboot
make atmega328 AVR_FREQ=16000000L BAUD_RATE=115200 LED=B5
```

| Property | Value |
|---|---|
| Size | 498 bytes of 512, at 0x7E00 like the factory one |
| Version word at 0x7FFE | 8.3 |
| Speed | 115200 baud, so USB uploads work as before |
| SHA-256 of `optiboot_atmega328.hex` | `73b0833cbac1550825c8cd67fcc24363cd0d2bdd38f6963f42feb29ee7b2ec96` |

Another compiler version gives different bytes: the copy in Optiboot's own repository differs from ours. The image isn't in this repo.

**Tested in the simulator only** (simavr, with a small test program instead of our firmware): the program ran at power-on, the bootloader answered after a request, and a 50-page upload survived a power cut every 7 pages.

## What you need

- The UNO R4 as the programmer, and six jumper wires.
- The robot's UNO with **the shield taken off**. The shield connects the tilt servo and the ultrasonic sensor to the programming pins ([pin map](pin-map.md)).
- The robot's USB cable **unplugged**. The R4 powers the UNO.

People on the Arduino forum report that the R4 can program an UNO R3 with these settings ([wiring and sketch](https://forum.arduino.cc/t/burn-bootloader-from-uno4-to-uno3/1205258), [a case that worked](https://forum.arduino.cc/t/arduino-uno-r4-wifi-as-bootloader-burner/1298093)). We haven't tried it.

| UNO R4 | Robot's UNO |
|---|---|
| D10 | RESET |
| D11 | D11 |
| D12 | D12 |
| D13 | D13 |
| 5V | 5V |
| GND | GND |

## Steps

1. Open the ArduinoISP example, add `#define USE_OLD_STYLE_WIRING` at the top, and upload it to the R4.
2. Connect the wires with the R4 unplugged, then plug it in.
3. **Read everything first,** which changes nothing. It also completes our backup, which has no EEPROM or fuses yet:

   ```
   avrdude -p atmega328p -c arduino -b 19200 -P <R4 port> -U flash:r:full.hex:i -U eeprom:r:eeprom.hex:i -U lfuse:r:-:h -U hfuse:r:-:h -U efuse:r:-:h -U lock:r:-:h
   ```

4. **Check before going on.** The signature is `1e 95 0f`, a second read gives the same files, and `hfuse` is `0xde` or `0xd6`. Those two values mean the chip starts in a 512-byte bootloader. **With any other value, stop:** Optiboot 8.3 would be in the wrong place. Keep the files private, like the rest of the backup.
5. **Erase and write.** The erase removes our firmware too, and the EEPROM as well if `hfuse` is `0xde`. The fuses aren't touched.

   ```
   avrdude -p atmega328p -c arduino -b 19200 -P <R4 port> -e
   avrdude -p atmega328p -c arduino -b 19200 -P <R4 port> -U flash:w:optiboot_atmega328.hex:i
   avrdude -p atmega328p -c arduino -b 19200 -P <R4 port> -U lock:w:0x0f:m
   ```

   The last line stops programs from overwriting the bootloader. avrdude may show the lock value as `0xcf`, because two of its bits aren't used.
6. Disconnect the R4, connect the robot's UNO over USB, and upload our firmware as usual. If that works, the bootloader works.

**To go back,** repeat step 5 with `full.hex` from step 3, which holds the factory bootloader and the firmware together.

## What our firmware would need

`bootloader::known()` recognises only the factory bootloader, so it would refuse the request until it learns this one. The jump changes too: Optiboot 8.3 listens when it's entered at 0x7E00 with the reset cause register, `MCUSR`, cleared.
