# Firmware

Our firmware for the robot's UNO, in stage 2, increment 3 ([roadmap](../docs/roadmap.md)). It drives both tracks from a computer or the IR remote, stops when it should, and reads the gyro, ultrasonic and battery. It can also turn by an angle, drive straight for a time, and follow a dark line by itself, the first of increment 3's modes. A second firmware, for the parked Wi-Fi dongle, lives in `dongle/`.

## Layout

The firmware is built from self-contained **units**, grouped in the four layers of the [architecture](../docs/architecture.md) (A2 and A4). Each unit has a README, a version in `library.properties`, a `CHANGELOG.md` with every version's reason and robot test, its code in `src/` and its unit tests in `tests/`.

| Folder | Contents |
|---|---|
| `uno/uno.ino` | Connects the units. No logic of its own beyond that |
| `uno/tests/` | [Tests of the whole firmware](uno/tests/README.md), on a computer with simulated hardware: every kind of stop, for everything that can move the robot |
| `uno/services/` | `safety` (the only code that decides what the motors do), `motion` (heading hold, and moves by angle and time), `battery`, `link` (the protocol), `scheduler` (the 10 ms frame), `diagnostics` (monitors, events, signal status) |
| `uno/devices/` | `button` (MODE button debouncing), `gyro` (turn rate and heading), `servos` (camera pan and tilt), `led` (the status LED), `ultrasonic` (distance, timed without blocking), `ir` (the remote: decoder, key table, arrow driving), `line` (the three line sensors and their calibration) |
| `uno/hal/` | `board`: the motor driver, battery divider and MODE button pins. `pinchange`: the one pin-change interrupt that the ultrasonic echo and the IR receiver share. Device units keep their own hardware code in files ending in `_hw.cpp`, which only build for the board |
| `uno/modes/` | `linefollow` (line tracking), `avoid` (obstacle avoidance), `follow`, `selfcheck` (the robot tests its own parts), `scan` (turns once and measures all round) |
| `dongle/` | A second firmware, for the UNO R4 WiFi that links the computer to the robot over Wi-Fi. Parked since 2026-11-16, because it hangs. See its [README](dongle/README.md) |
| `testing/` | The shared unit test harness, built with CMake on the host computer |

`python scripts/dev.py units` lists the units and their versions, and warns about a version without a changelog entry. `python scripts/dev.py apidocs` builds the interface pages of the units whose comments follow the [form](../docs/coding.md). Unit tests name the requirements they check in a comment, as described in [testing](testing/README.md).

## Build, test and flash

Install the tools in [tools.md](../docs/tools.md) first. From the repo root, on any system:

```
python scripts/dev.py setup          # once: the pinned Arduino cores and libraries
python scripts/dev.py build          # add --json for a report agents can read
python scripts/dev.py test           # everything; or one unit: dev.py test safety; or the whole firmware: dev.py test uno
python scripts/dev.py upload         # finds the port if only one is connected
```

Use `python3` instead of `python` where that's the name. The build fails if our code has compiler warnings, or breaks the T8 limits: 80% of flash and 512 bytes of free RAM. It reports the firmware version (from `uno/VERSION`), the git commit and every unit's version. Flashing needs the Upload-Cam switch on **Upload**.

CI builds the same image on every pull request and keeps it, with the build report, as a download on the run's page.

## Protocol

This is protocol version 15. Messages are short text inside braces, at 9600 baud. That's what the stock camera firmware's bridge forwards, so the same messages work over Wi-Fi: over the robot's own network since 2026-11-18, and before that through the [Wi-Fi dongle](dongle/README.md), now parked. The firmware ignores anything outside braces.

**From the computer:**

| Message | Meaning |
|---|---|
| `{D,left,right}` | Drive. Each track is -100 to 100 percent of the allowed maximum. Resend at least every 300 ms, or the robot stops (S3) |
| `{D,0,0}` | Neutral: brake, and release a held stop. After power-on and after every stop, the robot ignores other drive messages until it gets this one |
| `{S}` | Stop: brake both tracks |
| `{"N":100}` | Stop. The stock bridge sends this when a client disconnects |
| `{V}` | Ask for the version |
| `{P,pan,tilt}` | Point the camera: pan and tilt, each 0 to 180 degrees, 90 is the centre. The camera turns at 100 degrees a second, and the servos are released 0.5 s after they arrive |
| `{P,pan,tilt,speed}` | The same, at `speed` degrees a second, 0 to 999. 0 means as fast as possible (the servos jump). Added in protocol 4 |
| `{M,id,kind,value,speed}` | A move (F19), added in protocol 9. `id`: 1 to 255. `kind` 1 turns on the spot: `value` in degrees, -720 to 720 and not 0, positive left (counterclockwise seen from above); `speed` the fastest turn rate, 10 to 180 degrees a second. `kind` 2 drives straight: `value` in tenths of a second, 1 to 100; `speed` -100 to 100 percent and not 0, negative backward. Anything else gets `{E,1}`. Send `{D,0,0}` first, as for driving, then resend the same message at least every 200 ms while the move runs: the same id keeps it alive, and without it the robot stops after 300 ms (S3). A new id starts a new move; the id of the move that just ended is ignored, so use a new id for each move. A drive message, from the computer or the IR remote, ends a running move |
| `{L,id,speed}` | Track a line (F6), added in protocol 10. `id`: 1 to 255; `speed`: 15 to 60 percent. It works like a move: send `{D,0,0}` first, then resend it at least every 200 ms, with a new id for each run. A drive message ends it; a move message is ignored while it runs |
| `{A,id,mode,speed}` | Start a mode that drives by distance, added in protocol 12. `mode`: 2 obstacle avoidance (F7) or, from protocol 13, 3 follow (F8), or, from protocol 14, 4 the self-check (F20), as the key on the remote; or, from protocol 15, 5 the scan (F21), which has no key. `speed`: 20 to 50 percent; the self-check and the scan ignore it. Otherwise like `{L,...}`: `{D,0,0}` first, then a resend at least every 200 ms, with a new id for each run |
| `{C}` | Ask for the line sensors' calibration. Added in protocol 10 |

**From the robot:**

| Message | Meaning |
|---|---|
| `{V,version,commit,protocol}` | Firmware version, git commit and protocol version, at startup and on request (D4). The commit ends in `-dirty` if the build had uncommitted changes |
| `{T,ms,state,left,right,mV,faults}` | Telemetry, 10 times a second. `ms`: time since power-on, modulo 65536. `state`: 0 standby, 1 driving, 2 stopped. `left` and `right`: motor PWM, -255 to 255. `mV`: battery at Vin. `faults`: 1 link timeout, 2 battery low, 4 battery critical, 8 no floor (S8), added in protocol 11 |
| `{H,skipped,frame,bstat,e0,e1,...}` | Health, once a second. `skipped`: frames skipped since power-on. `frame`: the longest frame's work since the last health message, in µs (T2). `bstat`: the battery reading's signal status: 0 valid, 1 init, 2 substitute, 3 error, 4 not available. Then each diagnostic event's state, in the order of `EventId` in [diagnostics.h](uno/services/diagnostics/src/diagnostics.h): 0 not tested, 1 prefailed, 2 failed, 3 prepassed, 4 passed. Events today: battery sensor, frame overrun, link timeout, gyro comms, ultrasonic echo |
| `{G,heading,rate,gstat,dist,dstat,hold,corr}` | Sensors, 4 times a second. `heading`: 0 to 35999 hundredths of a degree since power-on, positive counterclockwise seen from above. `rate`: hundredths of a degree per second. `gstat`: the gyro's signal status, *init* until it has calibrated. `dist`: the ultrasonic distance in millimetres, meaningful only when `dstat` is 0 (valid); the last valid distance when 2 (substitute), and 0 otherwise. `dstat`: its signal status. `hold`: heading hold: 0 off (not a straight run), 1 holding, 2 holding on a substitute gyro reading, 3 no gyro, so no correction. `corr`: its correction in tenths of a percent, positive turning left. Protocols 3 and 4 had the first three fields, protocol 5 the first five |
| `{K,address,command,kind}` | An IR remote event. `kind` 0: a key's code (`address` is the frame's first two bytes, `command` its third), 1: that key's repeat code, sent once per hold, 2: a burst of pulses that couldn't be read (`address` is the pulse count), 3: the held key stopped sending codes and the robot stopped |
| `{R,id,result,turned}` | A move ended, sent once. `result`: 1 done, 2 stuck (a turn that didn't turn at full power, S7), 3 stopped (a stop, the link timeout, the battery, no neutral first, or a drive message took over), 4 no gyro, 5 timed out (a turn takes at most 10 s). `turned`: hundredths of a degree since the move began, positive left. A move that ends by itself brakes and holds the stop, so the next move or drive needs `{D,0,0}` first. Added in protocol 9 |
| `{L,seq,phase,rate,left,middle,right}` | 10 times a second while tracking a line. `seq` counts these messages modulo 100, so their 100 ms steps survive a Wi-Fi link that delivers them in bunches. `phase`: 1 waiting, 2 sweeping left, 3 sweeping right, 4 returning to the line, 5 following, 6 searching, 7 searching the other side. `rate`: the gyro's, in degrees a second. Then how dark each sensor sees, 0 to 100 percent. While these run, telemetry comes 5 times a second and the sensor message once a second. Added in protocol 10 |
| `{F,id,result}` | Line tracking ended, sent once. `id` is 0 if the IR remote started it. `result`: 1 stopped, 2 line lost, 3 no contrast, 4 no floor, 5 stuck, 6 no gyro, 7 timed out. Added in protocol 10 |
| `{A,seq,mode,phase,distance,filtered}` | 10 times a second while such a mode runs. `seq` as in `{L,...}`. `phase`, for obstacle avoidance: 1 waiting, 2 driving, 3 turning left, 4 looking left, 5 turning right, 6 looking right, 7 turning away, 8 looking ahead. For follow: 1 waiting, 2 following, 3 searching left, 4 searching right, 5 facing the object it found, 6 looking ahead. For the self-check: 1 waiting, 2 sensors, 3 camera, 4 left track forward, 5 back, 6 right track forward, 7 back. For the scan: 1 waiting, 2 and 3 the two halves of the turn. `distance`: by the last ping, in millimetres, 4000 for nothing in range. `filtered`: the median of the last three, which the mode uses; 0 while there aren't three. Telemetry and the sensor message slow down as while tracking a line. Added in protocol 12. **For the scan** there is one more field at the end, `angle`: how far the robot had turned when that ping was answered, in whole degrees since the scan started, positive left. Its `distance` is 0 if no ping was answered since the message before. Added in protocol 15 |
| `{Z,id,mode,result}` | Such a mode ended, sent once. `id` is 0 if the IR remote started it. `result`: 1 stopped, 2 no floor (S8), 3 no echoes, 4 no gyro, 5 stuck (S7), 6 boxed in, 7 nothing to follow, 8 the self-check finished, passed or not, 9 the scan finished. Added in protocol 12 |
| `{Q,id,failed,untested,left,right}` | The self-check's report, sent once, just before its `{Z,...}`. `failed` and `untested` are sums of: 1 battery, 2 gyro, 4 ultrasonic, 8, 16 and 32 the left, middle and right line sensors, 64 and 128 the left and right tracks. `left` and `right`: the power in percent that turned the robot with that track alone, 0 if none did. Added in protocol 14 |
| `{C,stored,floor...,line...,now...}` | The line sensors: 1 if a calibration is stored, then three values each for the floor, the line and the readings now, in the order left, middle, right. Sent on request and after each calibration. Added in protocol 10 |
| `{E,1}` | A message wasn't understood |

**Link budget.** At 9600 baud the link carries about 960 bytes a second, and the robot's messages should use at most half, so the Wi-Fi bridge, which runs at the same speed, keeps headroom. Since protocol 8 the slow-changing fields (longest frame time, battery status) are in the once-a-second health message, telemetry's `ms` wraps at 65536, and the sensor message comes 4 times a second. The move result is at most 17 bytes, once a move. Typical use, from the message lengths seen on the robot: about 38%. With every field at its widest at once and two IR codes a second: about 51%, which needs a broken battery reading (5-digit millivolts) to happen; with a working one, about 48%. While tracking a line, the line messages (typically 23 bytes) replace half of telemetry and most sensor messages, which comes to about 47% (calculated, not measured). The message of a mode that drives by distance is at most 24 bytes, so it needs about the same. A scan's is 4 bytes longer, 40 bytes a second more: about 51% (calculated, not measured), for the 12 s it takes.

**Changing a message.** Other programs read these messages, and so do old recordings, so every change a computer could notice gets a new protocol version, in `uno.ino`, `host/src/conq/protocol.py` and above. That includes how often a message comes and what a number means.

- **The next number goes to whoever merges first.** A pull request takes the base branch's number plus one. If another one merges before it, it moves up.
- **Add, don't reuse.** New fields go at the end of a message, where older readers ignore them, and new meanings get new numbers. Telemetry is the exception: with one or two more fields it would look like protocols 1 to 7, so a new value goes in another message.
- **`python scripts/dev.py protocol --base origin/main` checks it,** and so does CI: it fails if the messages differ from the base without a higher number, if `conq` has no name for a number the firmware sends, or if this page doesn't describe a message. [commands.txt](uno/services/link/tests/commands.txt) lists commands and what the firmware makes of them; a new command adds its examples there.
- **It reads names, not meanings.** Renaming what fills a field counts as a change, and a value that changes inside a unit under the same name doesn't show. Unit tests and review cover that.

`conq` says so when the robot speaks another version, and so does the replay page for a recording.

## How it runs

The firmware does its work in **frames of 10 ms** (T1), timed by `micros()`. Each frame reads the link, the IR remote and the MODE button, reads the gyro, runs a move if there is one, works out heading hold's correction, updates the safety supervisor and the motors, and reports to diagnostics. The battery is sampled every 2nd frame, telemetry goes out every 10th and health every 100th. If a frame's work takes longer than 5 ms (T2), the `frame overrun` event fails; if the firmware falls a whole frame behind, the missed frames are skipped and counted, not run late in a burst.

## What's linked in

Our code is Apache-2.0. The firmware image also contains the Arduino AVR core and any Arduino libraries pinned in `scripts/dev.py`, which are LGPL-2.1. That's fine for an open-source project: anyone can rebuild the image from this repo with other versions of them. Release notes will list these with their licences.

## What it does for safety

| Requirement | How |
|---|---|
| S1 | `{S}` or the MODE button brakes both tracks. The MODE button only ever stops the robot. The stop holds until a neutral `{D,0,0}`, so drive and move messages the computer keeps resending can't restart the robot. A move asks the supervisor for tracks only while it is already driving, so a move can't stand in for the neutral |
| S2 | OK on the IR remote brakes both tracks through the safety supervisor, and the stop holds like any other |
| S3 | Drive commands expire after 300 ms. A move counts from its last resend, so it stops 300 ms after the computer goes quiet. So does line tracking started from the computer; started with key 1 on the IR remote, it needs no computer and runs until it's stopped. If a computer is connected over Wi-Fi and that connection is lost, the stock camera board sends a stop, which ends that run too (`docs/hardware/camera-board.md`). Heading hold's correction is not a command and doesn't keep them alive |
| S4 | A 250 ms watchdog resets the UNO if the loop hangs, and the driver's pull-downs keep the motors off through a reset |
| S5 | The driver stays in standby from power-on until a neutral `{D,0,0}` and then a drive command. If the UNO resets mid-drive, resent drive messages don't restart the motors |
| S6 | Every mode starts from a stop, whatever was running before: the robot stands still for a second before it moves |
| S7 | A turn that doesn't turn at a quarter of the rate it aims for, at full power, for 1 s, stops and reports *stuck*. Obstacle avoidance also stops as *stuck* when something within 1.5 m gets less than 1 cm nearer or further in 2 s of driving, and follow when the object is more than 5 cm too far and the distance stays within 5 mm for 10 s of driving. Other straight drives don't check progress yet |
| S8 | When all three line sensors read about as dark as a line for 0.03 s, any command that drives a track forward stops the robot, wherever it comes from. The stop holds, and until the floor is back only driving backward works. A wide black line across the path stops it too. While tracking a line, that mode's own 0.3 s rule applies instead. Reversing over an edge isn't covered: the sensors are at the front. On 2026-12-31, with 0.05 s, the robot stopped by itself at a table's edge at 30%, and in two of three runs at 50%. In the other a hand caught it, perhaps too early. It wobbled at the edge at 50%, so the margin is thin. The 0.03 s version isn't tested on the robot yet |
| S9 | Under 7.0 V it reports a low battery. Under 6.4 V it brakes and won't drive until the battery is back above 6.8 V. The reading is filtered over about 0.3 s |
| S10 | PWM is limited so the motors' average voltage stays at or below 6 V |

The battery reading has no correction, and needs none: against a multimeter on 2026-11-20 it read 0.4% low at VIN ([power](../docs/hardware/power.md)).

## Driving and testing from the host computer

`conq`, from the [host package](../host/pyproject.toml), talks to the robot over its USB cable, over the robot's own Wi-Fi network (`--port tcp:192.168.4.1:100`, see [tools](../docs/tools.md#connecting-to-the-robot)), or through the [Wi-Fi dongle](dongle/README.md), parked for now, which it recognises by its USB IDs. Every command also takes `--json`. Over Wi-Fi, put the Upload-Cam switch on Cam; the robot doesn't restart when the port opens, so tests that check power-on are skipped, and commands report if the Wi-Fi link drops.

```
conq version                  # firmware version and commit
conq status                   # latest telemetry
conq drive f 30 0.5           # forward at 30% for half a second, then stop
conq turn 90                  # turn 90 degrees left with the gyro; -90 turns right; --rate 45 for slower
conq straight 30 2            # straight forward at 30% for 2 s, held straight by the gyro
conq line 60                  # calibrate over the line under the robot, then follow it; --speed 30 for slower
conq avoid 60                 # drive around for a minute, turning away from obstacles; --speed 30 for slower
conq follow 60                # keep about 20 cm from the object ahead
conq check                    # the robot tests its own parts and says which passed; it turns a little each way
conq scan                     # turn once on the spot and draw what is around the robot
conq calibration              # the line sensors' calibration, and their readings now
conq stop
conq camera left 30 up 20     # camera 30° left and 20° up from straight ahead, seen from behind
conq camera centre            # straight ahead; also right, down, or precise angles: conq camera 90 90
conq shell                    # interactive prompt, for people
conq test --list              # the robot tests in tests/robot/
conq test                     # run them all; logs and a report go to build/robot-tests/
conq live                     # watch the telemetry in the browser, and record it
conq replay                   # the latest recording as one web page; give two to compare them
```

`conq --help` lists every command. [Tools](../docs/tools.md#replaying-a-recording) explains the live and replay pages.

Robot tests that move the robot ask for confirmation, or need `--confirm-moves` when run by an agent or script. Questions only a person can answer, such as which way a track turned, can be answered in advance with `--answer tracks_correct=yes`.

We first ran our firmware on 2026-11-09; see the [notebook](../docs/notebook/2026-11-09-first-flash-of-our-firmware.md). Going back to the stock firmware is tested, so it isn't needed after every session.
