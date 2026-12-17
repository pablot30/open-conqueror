# 0014: Our own modes, with the stock robot as a starting point

**Date:** 2026-12-17. **Status:** accepted.

## Context

Until now the rule was "follow the manual's behaviour": the stage 2 requirements mirrored the stock modes, and the stock firmware filled the gaps. On 2026-11-18 the maintainer said we don't need to reproduce the stock software one feature at a time ([#71](https://github.com/pablot30/open-conqueror/issues/71)). Copying it limits what the project can show, and some stock behaviours work around limits our firmware doesn't have, such as turns timed instead of measured.

Before increment 3, the modes, the maintainer and Claude brainstormed what the robot should do ([summary on #71](https://github.com/pablot30/open-conqueror/issues/71#issuecomment-7818078583)). One fact shaped it: the ultrasonic is fixed to the front, and the pan/tilt servos carry the camera ([#93](https://github.com/pablot30/open-conqueror/issues/93)). So the ultrasonic looks sideways only when the whole robot turns.

## Decision

- **The stock robot is a starting point, not the target.** We keep a stock behaviour when it's good, change it when we have a better way, and add our own. Each change is written into the [requirements](../requirements.md), which define what our robot does. We still don't reproduce stock bugs.
- **Moves by angle and time come first.** The robot turns by a measured angle and drives straight for a set time, using the gyro, on any surface (F19). The modes and the computer build on these moves.
- **The four stock modes stay, improved:**
  - Line tracking calibrates itself and searches for a lost line by angle. The remote's threshold keys 4 to 6 are dropped.
  - Obstacle avoidance looks left and right by turning, and turns by angle.
  - Follow keeps its distance smoothly, and searches by turning before it stops.
  - Standby stays as it is. What the LED shows is designed in [#33](https://github.com/pablot30/open-conqueror/issues/33).
- **Two new on-board features:** a self-check that tests each part and reports the result (F20), and a scan that spins the robot and reports the distance at each heading (F21).
- **Modes the robot runs alone stay on the UNO;** they must work without a computer. Richer behaviours run on the computer and use the UNO's moves. This keeps the UNO within T8.
- **Stage 2 is done** when the moves and the on-board modes are checked on the robot. Anything that needs the computer, such as missions as scripts, record and replay, or camera mapping, belongs to stages 3 and 4.

## Consequences

- `AGENTS.md` and the [vision](../vision.md) no longer say to follow the manual. The requirements change in the same pull request as this record.
- Increment 3 adds F19, F20 and F21. Its order is the moves, then the modes, the self-check and the scan if it fits.
- With no stock behaviour to compare against, each new requirement needs its own check on the robot, and its numbers start as *proposed*.
- Wall following and a sentry mode are dropped for now, since the ultrasonic can't point sideways. They come back if turning proves quick and accurate enough, or with new hardware in stage 5.
