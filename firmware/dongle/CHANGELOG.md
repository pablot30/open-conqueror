# Changelog: Wi-Fi dongle

One changelog for the whole dongle firmware, its `relay` unit included. The newest change is on top. The rules are in [decision 0012](../../docs/decisions/0012-versions-and-a-stable-main.md#update-2026-12-30-changelogs).

## 0.1.0-dev, in development

Parked since 2026-11-16, because it hangs ([decision 0011](../../docs/decisions/0011-wifi-dongle.md#update-2026-11-16-parked)).

- **2026-11-16, relay 0.2.0:** rejoins the network it knows without scanning, and spaces its attempts, because the R4 had hung twice after losing the link. *Robot test:* it joined, passed telemetry for about 40 s and hung a third time, so rejoining after a power-off was never tested ([notebook](../../docs/notebook/2026-11-16-wifi-dongle-latency.md), [#50](https://github.com/pablot30/open-conqueror/pull/50)).
- **2026-11-16:** sends the Wi-Fi chip fewer commands per loop, because each one costs about 5 ms. *Robot test:* the median round trip fell from 295 ms to 73 ms at the driving rate, with nothing lost in 60 s ([notebook](../../docs/notebook/2026-11-16-wifi-dongle-latency.md), [#50](https://github.com/pablot30/open-conqueror/pull/50)).
- **2026-11-16, relay 0.1.0:** the first version, which passes messages between USB and the robot's Wi-Fi, because the robot's USB cable is too short for floor tests. *Robot test:* 30 of 30 requests answered and no telemetry lost in 30 s, standing still ([#39](https://github.com/pablot30/open-conqueror/pull/39)).
