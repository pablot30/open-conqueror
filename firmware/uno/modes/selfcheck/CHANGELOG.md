# Changelog: selfcheck

What changed in each version of this unit, why, and the robot test behind it. The newest is on top. The rules are in [decision 0012](../../../../docs/decisions/0012-versions-and-a-stable-main.md#update-2026-12-30-changelogs).

## 0.1.1, 2026-12-31

- **What:** a line sensor counts as unplugged only if it reads dark with the pull-up on and not without it.
- **Why:** with the robot 30 cm in the air, connected sensors read 1016 to 1018, over the limit of 1015, so the check called them failed (F20).
- **Robot test:** not yet: the lifted and unplugged runs of `self_check`.

## 0.1.0, 2026-12-30

- **What:** the first version: battery, gyro, ultrasonic, line sensors and tracks, with a report of what passed, failed or wasn't tested.
- **Why:** to know before a run whether the robot's parts work (F20).
- **Robot test:** run on 2026-12-31 with `self_check`, over Wi-Fi. Healthy, held, quiet, remote and unplugged passed; lifted failed for the line sensors ([#154](https://github.com/pablot30/open-conqueror/pull/154)).
