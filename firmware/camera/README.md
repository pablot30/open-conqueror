# Camera board firmware

Our own firmware for the robot's ESP32-S3 camera board ([#153](https://github.com/pablot30/open-conqueror/issues/153), [decision 0018](../../docs/decisions/0018-camera-board-in-parallel.md)). **It hasn't run on the real board yet.**

This first version works on the desk with only a USB cable. It reports its version, memory and image sensor, and sends photos to the computer. It has no Wi-Fi yet and doesn't touch the pins that go to the UNO, so **the robot can't drive over Wi-Fi until the factory firmware is back on the board**.

## Desk test

You need the USB-A to USB-C cable, esptool ([tools](../../docs/tools.md#esptool)) and your private backup of the factory firmware. It takes one cable change and no driving.

1. Download `firmware-camera-...` from the pull request's CI run, and unzip it.
2. Switch the robot off, **unplug the camera board's 4-pin cable**, and connect the board to the computer ([why](../../docs/hardware/camera-board.md#hardware)).
3. Hold BOOT, press RESET, release BOOT. Then flash, and press RESET when it's done:

   ```
   esptool --chip esp32s3 --port <port> --before no-reset --after no-reset write-flash 0 camera-flash-at-0.bin
   ```

4. The green LED blinks once a second when the camera works, and five times a second when it doesn't. Take a photo, and then photos for 10 minutes:

   ```
   conq photo
   conq photo --minutes 10
   ```

   The first command reports the memory and the sensor, and saves `photo.jpg`. The second fails if the board restarts.
5. **Put the factory firmware back.** Hold BOOT, press RESET, release BOOT, and then:

   ```
   esptool --chip esp32s3 --port <port> --before no-reset --after no-reset write-flash 0 flash.bin
   esptool --chip esp32s3 --port <port> --before no-reset --after no-reset verify-flash 0 flash.bin
   ```

   Press RESET, disconnect USB, plug the 4-pin cable back in and check that the robot's video works.

If anything goes wrong, step 5 still works: the chip's own loader is in ROM, and flashing can't change it.

## Messages

Text in braces over USB, protocol version 1. Everything outside braces is ignored.

| Request | Answer |
|---|---|
| `{V}` | `{V,version,commit,protocol}` |
| `{I}` | `{I,ms,reset,flash,psram,sensor,error,heap}`: time since the start; ESP-IDF's reset reason; bytes of flash and PSRAM; the sensor's product ID, 13920 for an OV3660; the camera's error, 0 if it started and -1 while it's starting; the lowest free memory so far |
| `{P}` | `{P,length,crc32}` and a line end, then the JPEG's bytes. A length of 0 means there's no photo |
| Anything else | `{E,1}` |

ESP-IDF's own log goes to the chip's UART0, not to USB.

## Build

CI builds every pull request with ESP-IDF 5.5.7 and keeps one image to flash at address 0. To build it yourself, activate that ESP-IDF version and run `python scripts/dev.py build --target camera`. The drivers' versions are pinned in `main/idf_component.yml`.

The flash has two app slots, so that a later version can update itself over Wi-Fi and go back to the last one that worked. We don't burn any of the chip's eFuses, because that can't be undone.
