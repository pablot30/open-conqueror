# Camera board firmware

Our own firmware for the robot's ESP32-S3 camera board ([#153](https://github.com/pablot30/open-conqueror/issues/153), [decision 0018](../../docs/decisions/0018-camera-board-in-parallel.md)). **It hasn't run on the real board yet.**

Over USB it reports its version, memory and image sensor, and sends photos. Over Wi-Fi it takes signed updates of itself from a paired computer, and carries that computer's messages to the UNO and back. **Driving through it has only been simulated.** Until it has passed on the robot, put the factory firmware back after each desk session.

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
5. Try Wi-Fi and updates, as in the [next section](#wi-fi-and-updates). Without this step, the board stays off Wi-Fi.
6. **Put the factory firmware back.** Hold BOOT, press RESET, release BOOT, and then:

   ```
   esptool --chip esp32s3 --port <port> --before no-reset --after no-reset write-flash 0 flash.bin
   esptool --chip esp32s3 --port <port> --before no-reset --after no-reset verify-flash 0 flash.bin
   ```

   Press RESET, disconnect USB, plug the 4-pin cable back in and check that the robot's video works.

If anything goes wrong, step 6 still works: the chip's own loader is in ROM, and flashing can't change it.

## Wi-Fi and updates

**Rehearsed in an emulator only, on 2026-12-31.** The emulator has no Wi-Fi, so joining a network is untested.

1. **Make your key, once.** It signs updates, and stays on your computer in `.open-conqueror` in your home folder, protected by a passphrase. Whoever has it can install anything on your robot, so keep a copy somewhere safe.

   ```
   pip install -e "host[signing]"
   conq board key
   ```

2. **Pair, over USB.** This gives the board your public key, a random key shared with this computer, and the Wi-Fi password, which it asks for. `pair` takes a 2.4 GHz network with WPA2 or WPA3.

   ```
   conq board pair --wifi "<network>"
   ```

3. **Sign and install, over Wi-Fi.** `open-conqueror-camera.bin` is in the same CI download as the image to flash. Leave the USB cable in for power.

   ```
   conq board sign open-conqueror-camera.bin
   conq board update open-conqueror-camera.update
   conq board status
   ```

`update` waits for the new version and connects to it, which is what lets it stay. If the new version can't be reached for 3 minutes, or crashes, the board goes back to the one before. [updater](services/updater/README.md) says how this is protected.

**What to check on the desk:** the update installs; `conq board update` refuses a file signed with another key; and `conq photo --minutes 60` reports no restart with Wi-Fi on.

Flashing `camera-flash-at-0.bin` over USB erases the Wi-Fi password and keys, so pair again after it. To remove everything from your computer, delete the `.open-conqueror` folder.

## The robot, through the board

**Rehearsed in simulation only, on 2026-12-31.** With the board paired, on the robot, and the Upload-Cam switch on Cam:

```
conq status --port board
```

Every `conq` command works with `--port board`, or with `CONQ_PORT=board` set once. If the board's address has changed, use `--port board:<address>`. Only one computer can be connected at a time.

Only the paired computer can drive. When it disconnects or goes silent, the robot stops and waits for a neutral. [bridge](services/bridge/README.md) says how messages are protected and what stops the robot in each case.

**Don't connect USB while the board is on the robot** ([why](../../docs/hardware/camera-board.md#hardware)).

## Messages

Text in braces over USB, protocol version 3. Everything outside braces is ignored.

| Request | Answer |
|---|---|
| `{V}` | `{V,version,commit,protocol}` |
| `{I}` | `{I,ms,reset,flash,psram,sensor,error,heap}`: time since the start; ESP-IDF's reset reason; bytes of flash and PSRAM; the sensor's product ID, 13920 for an OV3660; the camera's error, 0 if it started and -1 while it's starting; the lowest free memory so far |
| `{P}` | `{P,length,crc32}` and a line end, then the JPEG's bytes. A length of 0 means there's no photo |
| `{N}` | `{N,state,address,signal,reason}`: Wi-Fi 0 off, 1 joining, 2 joined; the signal in dBm; ESP-IDF's reason for the last failure |
| `{B}` | `{B,slot,trial,number,paired}`: the slot that runs, 0 or 1; 1 if this version is on trial; the installed update's number, 0 after flashing over USB; 1 if it has keys |
| `{W,name,password}` | `{W,0}`. Both in hexadecimal. Both empty turns Wi-Fi off |
| `{K,link,updates}` | `{K,0}`. The key shared with the computer, 32 bytes, and the public key for updates, 65 bytes, in hexadecimal |
| A wrong setting | `{E,2}` |
| Anything else | `{E,1}` |

**Over the network,** on TCP port 7310, both sides first prove that they hold the key ([pairing](services/pairing/README.md)); the board answers `{E,3}` if that fails. Then only `{V}`, `{I}`, `{N}`, `{B}` and these work:

| The computer sends | The board answers |
|---|---|
| `{F}` and the package's first 192 bytes | `{F,0}` to go on, or `{F,reason}` and the end of the connection. The reasons are in `services/updater/src/updater.h` |
| The firmware | `{F,0}`, and it restarts into the new version; or `{F,reason}` |
| `{R}` | `{R,0}`. From then on, the connection carries only messages to and from the UNO, each with its proof. The format is in `services/bridge/src/bridge.h` |

ESP-IDF's own log goes to the chip's UART0, not to USB.

## Build

CI builds every pull request with ESP-IDF 5.5.7 and keeps one image to flash at address 0. To build it yourself, activate that ESP-IDF version and run `python scripts/dev.py build --target camera`. The drivers' versions are pinned in `main/idf_component.yml`.

The flash has two app slots, so that it can update itself over Wi-Fi and go back to the last version that worked. We don't burn any of the chip's eFuses, because that can't be undone.

`python tests/emulator/camera_update.py` rehearses updates in Espressif's emulator, with the real bootloader, flash and signatures. It needs that ESP-IDF environment and Espressif's [QEMU](https://github.com/espressif/qemu) on `PATH`, and takes about 5 minutes. `python tests/emulator/robot_bridge.py` rehearses driving in the same emulator, joined to the real UNO firmware on its [simulated robot](../uno/tests/README.md), and takes about a minute. CI doesn't run either.
