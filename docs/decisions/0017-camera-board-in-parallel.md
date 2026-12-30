# 0017: The camera board is built in parallel

**Date:** 2026-12-30. **Status:** accepted. Changes the timing in [0004](0004-own-protocol-and-control-page.md), where the camera firmware followed the UNO's.

## Context

The roadmap finished one stage before starting the next, so our camera board firmware waited for the whole UNO stage. Three things spoke against waiting:

- **The maintainer is the bottleneck.** Every UNO update needs a cable, the Upload-Cam switch and the maintainer's hands. With our firmware on the camera board, the UNO can be flashed over Wi-Fi (D2). The factory camera firmware can't do that.
- **The UNO doesn't need new hardware for it.** In the simulator, our firmware restarts into the factory bootloader by itself ([#152](https://github.com/pablot30/open-conqueror/issues/152)).
- **Most of the work needs no robot,** so agents can do it while the maintainer is away.

## Decision

- **Work on the camera board's firmware starts now, next to stage 2.** Stage 2's own goals and order don't change.
- **It's an ESP-IDF project** in `firmware/camera/`, in C++ and with units like the UNO's. CI builds it, so nobody needs ESP-IDF on their computer.
- **The factory camera firmware goes back on the board after each desk session,** until ours can carry the robot's messages. Robot tests over Wi-Fi depend on it.
- **We never burn the chip's eFuses.** That can't be undone.

## Consequences

- Two firmwares now compete for the maintainer's time at the robot. Each desk session has to be short, and robot tests of stage 2 come first.
- Wireless flashing of both boards (D2, D3) can arrive during stage 2, where the requirements already put it.
- Stage 3 keeps its meaning: it's done when no ELEGOO code runs on the robot.
