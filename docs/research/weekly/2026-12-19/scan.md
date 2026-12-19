# General scan

Part of the [weekly research report of 2026-12-19](../2026-12-19.md), by the researcher (decision 0015). Sources were read on 2026-12-19.

First weekly scan. It covers (a) features for increment 3, (b) testing firmware without a person at the robot, and (c) similar open projects. Labels: **verified** means I read it in the cited source today. **inference** is my reasoning. **unverified** means I saw it but couldn't open the source.

**Couldn't reach:** docs.wokwi.com, www.qemu.org, arxiv.org and dev.to don't resolve in this session, and the GitHub API was refused. I read Wokwi's docs from its GitHub repo instead. QEMU's AVR target isn't covered, and neither is the arXiv paper under Watching.

## Findings

### 1. Turning by angle: control the angle, and damp with the gyro rate (F19)
- **What:** Pololu's RotationResist example for its Zumo tracked robot sets its spin from `-(turnAngle)/(turnAngle1/56) - turnRate/20`. That's a proportional term on the angle turned plus a damping term on the gyro's rate, limited to max speed and sent to the tracks as opposite speeds. The example uses no encoders [2] (**verified**). Its header says to change the constants for different batteries or motors [2] (**verified**).
- **Here:** `firmware/uno/services/motion/README.md` has only heading hold: "a small PI controller on the gyro's heading", trim limited to ±5%, "Speed holding and the modes come later." Increment 3 starts with F19 (turns within ±5°, `docs/requirements.md`).
- **Proposal:** Build the F19 turn as a PD controller on the angle still to go, with the gyro's rate as the D term. A pure-P turn overshoots because the tracks keep moving (**inference**). Add a minimum speed so the tracks don't stall on carpet (#70), and count the turn done when the error is under a tolerance and the rate is near zero. Unit-test it against the simulated robot already in `motion/tests/test_motion.cpp`. Over a 360° turn, the 1.2°/min bias drift in `docs/notebook/2026-11-20-heading-hold-on-the-floor.md` costs well under 1° (**inference**).
- **Effort:** small, inside the F19 issue. **Confidence:** medium. The pattern is verified; the gains for our robot aren't known.

### 2. Line tracking: calibrate by sweeping, then use PD on a weighted position (F6, T5)
- **What:** Pololu's LineFollower calibrates by spinning in place to "sweep the sensors over the line": 120 loop passes, turning one way, back, and returning. It then runs PD on the line position (`error/4 + 6*(error-lastError)`) with no integral term, which it calls "generally not very useful for line following". It steers by slowing one track, never reversing it, and limits each track to 0 to max [1] (**verified**). It uses 5 sensors [1] (**verified**).
- **Here:** F6 already says "calibrates itself by turning over the line", and T5 asks for per-sensor calibration. Our three line sensors are **analog**, not digital: they read 90 to 970, and the right one reads about 100 counts low (`docs/notebook/2026-11-06-first-sensor-readings.md`, measured on the robot).
- **Proposal:** Normalise each sensor between its own sweep minimum and maximum, then compute a weighted-average position from the three. That gives a continuous error for PD, not three on/off states (**inference**). Reuse F19's turn for the sweep and for the "search by a set angle each way" in F6. Write it as a pure function so it can be unit-tested on the host, as the motion unit is.
- **Effort:** medium, the core of F6. **Confidence:** medium. With 3 sensors, the position is coarser than Pololu's 5 (**inference**).

### 3. Running the real UNO image in a simulator: simavr is usable now, Wokwi has limits — *maintainer decision suggested*
- **What:** simavr simulates the ATmega48/88/168/**328**, including the watchdog, timers, UART, i2c master and slave, ADC, EEPROM, and IO ports "including pin interrupts". It writes cycle-accurate VCD traces [3] (**verified**). It's GPL-3.0, its page names Linux and macOS and doesn't mention Windows [3] (**verified**), and it had commits on 2026-11-19 [3] (**verified**). Peripherals outside the chip, such as the MPU6050 and the ultrasonic, have to be written as C models; the page points to its examples for that [3] (**verified**).
- Wokwi CI runs firmware in Wokwi's cloud. It needs a token. Its free plan gives 50 simulated minutes per 30 days, with at most 5 minutes per session, and firmware is uploaded and then deleted [5][6] (**verified**). Its HC-SR04 part sets a distance from 2 to 400 cm [7] (**verified**). The pages I read don't confirm Arduino Uno support in the CLI (**unverified**). Snippets say MPU6050 values can be set from scenarios (**unverified**).
- **Here:** `docs/architecture.md` A2 tests everything above the hardware layer on the host, and A4 allows `sim/ hil/` "only when someone builds them". AGENTS.md lists S4's watchdog reset as not covered yet. Nothing today runs the built `.hex`.
- **Why it matters:** The vision's end goal is testing without a person at each step (`docs/vision.md`). simavr could check S4 (force a hang, see a reset with the motors off) and T1/T2 (frame timing from cycle counts) on every pull request, with no robot. Host unit tests can't reach either, because both are in `hal/` (**inference**).
- **Effort:** a spike of 1 to 2 days for the watchdog and frame timing with no sensor models. Gyro and ultrasonic models are more work. **Confidence:** medium on what simavr supports, low on effort.

### 4. Similar open projects: little to learn yet
- One open Elegoo robot-car project, for the V3 car with the same sensor set, extends ELEGOO's code. It adds better obstacle avoidance (more servo angles, speed by distance) and line tracking that goes around objects. It's GPL-3.0, built with PlatformIO, and mentions no tests or simulation [4] (**verified**). Search results suggested no from-scratch, tested firmware for these kits (**unverified**, I read only one project). Its "go around an object on the line" behaviour fits our subsumption design (architecture A2: "obstacle close outranks" line following) as a later extra (**inference**).
- **Proposal:** none now. Check again in a later scan with a wider search.

## Decision draft (for finding 3)

**Question:** Should CI run the built UNO firmware in a simulator, and which one?

| Option | For | Against |
|---|---|---|
| A. simavr, in a Linux CI job only | ATmega328P, watchdog, i2c and pin interrupts supported; active; runs locally with no account [3] | GPL-3.0 tool (we only run it, nothing is linked in: **inference**); Windows not mentioned, which clashes with the cross-platform rule unless it stays CI-only or runs under WSL (**inference**); sensor models are ours to write |
| B. Wokwi CI | Ready-made parts with sliders and scenarios [5][7] | Cloud and account; 50 min/month free; Uno support unconfirmed; a token is a secret to manage |
| C. No simulator yet | Nothing to install | S4's watchdog reset and T2 stay robot-only checks |

**Not known:** whether simavr's TWI behaves well enough for our gyro driver, and how long a model of the MPU6050 takes to write.
**Recommendation:** A, as a time-boxed spike after F19, limited to the S4 watchdog check and the frame timing. Keep it CI-only, listed in `docs/tools.md` with how to remove it. Revisit B if we need many scenario-driven sensor tests.

## Watching
- arXiv 2606.16190 (June 2026): an LLM agent building, flashing and fixing firmware with hardware-in-the-loop feedback, reported as raising success "from 0% to 80%" on the hardest tasks. Search snippet only, **unverified**: open it when arxiv.org can be reached.
- QEMU's `arduino-uno` machine: compare its peripheral support with simavr's once qemu.org can be reached.
- Wokwi CI's Uno support and MPU6050 scenario controls, from docs.wokwi.com.
- Commercial AI hardware-in-the-loop products (such as BootLoop): vendor claims only so far.

## Sources
1. https://github.com/pololu/zumo-32u4-arduino-library/blob/master/examples/LineFollower/LineFollower.ino, read 2026-12-19
2. https://github.com/pololu/zumo-32u4-arduino-library/blob/master/examples/RotationResist/RotationResist.ino, read 2026-12-19
3. https://github.com/buserror/simavr (and /commits/master), read 2026-12-19
4. https://github.com/gelanchez/arduino-robot-car, read 2026-12-19
5. https://github.com/wokwi/wokwi-cli, read 2026-12-19
6. https://github.com/wokwi/wokwi-docs/blob/main/docs/wokwi-ci/getting-started.md, read 2026-12-19
7. https://github.com/wokwi/wokwi-docs/blob/main/docs/parts/wokwi-hc-sr04.md, read 2026-12-19
