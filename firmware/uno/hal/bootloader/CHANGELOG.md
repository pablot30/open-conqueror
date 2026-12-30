# Changelog: bootloader

What changed in each version of this unit, why, and the robot test behind it. The newest is on top. The rules are in [decision 0012](../../../../docs/decisions/0012-versions-and-a-stable-main.md#update-2026-12-30-changelogs).

## 0.1.0, 2026-12-30

- **What:** the first version. `known()` recognises the factory bootloader, and `enter()` restarts into it.
- **Why:** the factory bootloader only listens after an external reset, and no wire lets the camera board cause one. This is the UNO's half of flashing it over Wi-Fi (D2).
- **Robot test:** not yet: `bootloader`, over USB ([#155](https://github.com/pablot30/open-conqueror/pull/155)).

### Decisions

- **2026-12-30:** we jump past the factory bootloader's reset check rather than replace the bootloader. Replacing it needs a programmer, and a mistake can't be repaired over USB. The [other way](../../../../docs/hardware/replacing-the-uno-bootloader.md) is prepared in case the jump fails on the robot.
