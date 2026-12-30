# Journey

The story of the project, one dated entry per milestone or memorable moment. It's raw material for write-ups and videos later. The technical details live in the [notebook](notebook/README.md) and the [decisions](decisions/README.md), so entries here stay short and link to them.

Photos and videos are too large for the repo. The maintainer keeps them privately, and entries name the files.

## 2026-11-03: The idea

The kit is assembled and working. A first read of ELEGOO's firmware finds it fills 98% of the UNO's flash and has bugs the compiler warns about. We agree on the idea: rebuild the software from scratch through AI-driven development, starting with the stock hardware. We pick the name `open-conqueror`. See the [first look at the stock firmware](notebook/2026-11-03-first-look-at-stock-firmware.md).

## 2026-11-04: First commit and the backup that lied

The docs get their first local commit. Backing up the UNO, the EEPROM read succeeds twice and still turns out to be a copy of flash, because the bootloader can't read EEPROM. **Story:** "a clean read can still be wrong". See [backing up the UNO](notebook/2026-11-04-backing-up-the-uno.md).

## 2026-11-06: The robot meets the computer

- **Sensor tests:** the first recording misses everything because there's no start signal. The fix is "reply go, wait 15 seconds".
- **The left/right mix-up:** standing in front of the robot swaps its left and right. We record a wrong conclusion and correct it a day later. **Story:** agree on conventions before testing.
- **The camera board:** a USB-C to USB-C cable can't power it, because it lacks two small resistors. The backup works over a USB-A cable.
- **Motors:** the first run, filmed by hand on a table, settles nothing. The second, from behind with a fixed phone, confirms the channels and a stock bug. Both videos were test footage; better ones get filmed later.

See the notebook entries for [sensors](notebook/2026-11-06-first-sensor-readings.md), the [camera board](notebook/2026-11-06-backing-up-the-camera-board.md) and [motor channels](notebook/2026-11-06-motor-channels.md).

## 2026-11-08: From poking at the robot to planning

- **The failed prediction:** reading the code said obstacle mode wouldn't start on a clear path. On the robot, it drove off.
- **Less measuring:** we decide not to film the stock modes as a reference, because the backups let us measure stock firmware later.
- **Publishing:** we decide to publish once our own firmware works, not before ([0005](decisions/0005-publish-with-first-working-firmware.md)). The repo goes to GitHub as private.
- **Requirements:** features, safety goals derived from hazards, and quality rules including full MC/DC coverage and no new static analysis findings. See the [requirements](requirements.md).
- **Protecting main:** GitHub can't protect a private repo's branches on the free plan, so a git hook does it for now.

## 2026-11-09: Back to basics

Stage 2 planning has grown into MISRA mappings, MC/DC coverage, description files, signed releases and three more research reports, for firmware that doesn't exist yet. We stop and cut it back to a walking skeleton: drive, stop and stay safe over USB, then grow in increments that each run on the robot. **Story:** planning for problems you don't have yet can stop you shipping anything. See [decision 0006](decisions/0006-walking-skeleton-first.md).

## 2026-11-09: Our firmware drives the robot

The same evening, the walking skeleton runs on the robot. The agent flashes it and drives it from the computer while the maintainer watches. Every track turns the right way, and the robot stops on command and when the link goes quiet. Testing on the robot finds a bug the unit tests missed: a MODE press stopped the robot for only a tenth of a second, because the computer's next drive message started it again. **Story:** a stop has to hold, and you only see that it doesn't when the whole system runs. See [first flash of our firmware](notebook/2026-11-09-first-flash-of-our-firmware.md).

## 2026-11-11: Values before structure

A day with no robot. We decide how to test, trace and release ([0007](decisions/0007-testing-releases-and-traceability.md)), and the maintainer stops a first release of the walking skeleton: a release has to earn its name through release candidates and time on the robot. We write down the project's values (fun to play, safe to fail, simple to grow, open to people and agents) and a bigger vision: modes that combine, a robot that knows its own health, and tanks and drones on missions together. Then the architecture: guard, gateway and brain roles, robots that talk to each other, self-contained units, and a health model built from public standards. Four of the eight research reports are published. **Story:** a version number isn't a release.

## 2026-11-12: The tests live in the repo

The repo is restructured to match the architecture: firmware units, the `conq` command and robot tests in the repo. The agent flashes the build and runs all four robot tests itself; the maintainer watches the tracks and presses the MODE button when asked. Everything passes, and for the first time the result is a [test report](test-reports/2026-11-12-increment-1/README.md) that traces each requirement to a test, a log and the exact commit. **Story:** the same session as three days earlier, but this time anyone can rerun it.

## 2026-11-12: Increment 2 starts, and two pull requests vanish

The same evening, the 10 ms frame, diagnostics, the gyro, the camera servos and the status LED arrive in two pull requests. Renaming their branches to the new naming standard closes both on GitHub, so they're opened again as #17 and #18 and merged six minutes later. One of them is 1,876 lines. **Story:** a rule written down at 22:24 ([0009](decisions/0009-issues-branches-and-commits.md)) and a pull request nobody could review in six minutes, side by side.

## 2026-11-15: Three devices and a stack of pull requests

- **An agent worked unattended:** the pull request for smooth camera moves, opened on its own by a scheduled cloud agent on 2026-11-12, is merged.
- **The ruler test:** the ultrasonic is checked against a tape measure at six distances. The first version read the book while it was still being placed, so the test now waits for the person to say it's in place, and compares with the tape, not the asked distance.
- **The IR remote:** the maintainer records our remote's key codes with a robot test, and the arrows drive with the tracks lifted.
- **Heading hold** is built, but the 20 cm USB cable rules out the floor test it needs.
- **The stack:** three pull requests built on each other were merged into each other's branches, not into `main`. It takes a fourth pull request (#35) to bring them home. **Story:** a stack merges cleanly only from the bottom up.

## 2026-11-16: A dongle, a cleaner computer and a second opinion

- **One copy of everything:** the computer held two copies of every Arduino board package, about 1 GB, kept by build profiles, plus the leftovers of an Arduino IDE removed two weeks earlier. The build now uses one pinned copy of each ([tools](tools.md)).
- **Versions:** units, components and releases each get their own version ([0012](decisions/0012-versions-and-a-stable-main.md)).
- **The Wi-Fi dongle:** a spare UNO R4 WiFi on the computer's USB joins the robot's own Wi-Fi, so tests can leave the table ([0011](decisions/0011-wifi-dongle.md)). At first a message and its reply take 0.3 s. A timing probe finds the R4's Wi-Fi chip costing 5 ms a call, and fewer calls bring it to 0.07 s. A filler byte meant to help makes it worse. In the afternoon the link freezes for 1.5 s at a time until the robot is restarted, and the dongle hangs twice. The first stop test over Wi-Fi fails. The robot's 300 ms timeout still stops it every time. See the [dongle](../firmware/dongle/README.md) and #34.
- **A second opinion:** asked to review the project, Claude Fable 5.2 finds that none of the 20 merged pull requests had a review. From now on the other vendor's model reviews each one ([review](research/2026-11-16-project-review.md)).
- **Ready to publish?** An audit of the whole history, every branch and every pull request finds no secrets, vendor code or personal email addresses.

**Story:** the link that worked in the morning failed in the afternoon, with the same firmware.

## 2026-11-18: The robot's own Wi-Fi, and Dependabot

- **No dongle needed:** `conq` talks to the robot directly over the robot's own Wi-Fi network, so floor tests can leave the cable behind. Setup steps say how to keep the computer protected on that open network.
- **Dependabot** starts checking Python packages and GitHub Actions every week, and its first four pull requests arrive the same day.
- **Carpet:** the remote turns the robot smoothly on a table, but on carpet the tracks can't turn it, and nothing notices (#70). That observation becomes the idea of moves that the gyro confirms.

## 2026-11-20: Increment 2 passes

Heading hold drives 2.14 m with 3.5 cm of drift, and every increment 2 robot test passes on one firmware commit ([report](test-reports/2026-11-20-increment-2/README.md)). The ultrasonic misses its 1 cm limit at three distances. The maintainer passes it by judgement, since the tape is the weak part. **Story:** 19 commits in a day, and the first report run partly over Wi-Fi.

## 2026-12-17: Back after four weeks, and the project gets a steward

- **Our own modes:** the stock robot becomes a starting point, not the target ([0014](decisions/0014-our-own-modes.md)). Moves confirmed by the gyro (F19), a self-check (F20) and a scan by turning (F21) come first in increment 3.
- **A pause to rethink:** the first F19 pull request held only logic, with a new version number, and nothing on the robot. The maintainer stops and asks how we work. The answer is a set of roles ([0015](decisions/0015-roles-and-rhythm.md)):
  - a researcher on Saturdays and a steward on Sundays;
  - a review responder that answers Codex as soon as it reviews;
  - builders that take `ready` issues in the cloud.

  Each one's instructions live in [`docs/agents/`](agents/README.md). Feature pull requests stay drafts until the robot test passes, and hard trade-offs stay with the maintainer.
- **T3 relaxed** to 2 cm or 2%, and the old result reassessed in the trace rather than rewritten.
- **The first builder** starts on F19 the same evening, unattended.

**Story:** the maintainer asked for less process and got more agents. The agents carry the process, and the maintainer keeps the decisions.

## 2026-12-30: Work in parallel, and trust by risk

- **No more one stage at a time:** waiting for each stage to finish would take too long, so our own camera board firmware starts next to the UNO's modes ([#156](https://github.com/pablot30/open-conqueror/pull/156)). By the evening, nine draft pull requests are open, most of them waiting for the robot.
- **Who approves what:** agents now merge tools and documents once CI and Codex pass. The maintainer keeps the robot, safety and the direction ([0017](decisions/0017-who-merges-what.md)).
- **The builder is paused** after two weeks. Work starts in the maintainer's Claude project, which knows what else is running.

**Story:** the maintainer stops being the gate for everything, and becomes the gate for what only a person beside the robot can judge.

## Ideas for content

- How an AI agent and an engineer split the work on real hardware: who touches the robot, and who writes and checks.
- Lessons from testing physical hardware with an AI in the loop: start signals, viewpoints, fixed cameras.
- Automotive engineering practice on a hobby robot: safety goals, DTC-style diagnostics, MC/DC coverage.
