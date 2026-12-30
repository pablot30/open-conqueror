# Changelog: conq

One changelog for the whole host package. The newest change is on top, with the date it reached `main`. The rules are in [decision 0012](../docs/decisions/0012-versions-and-a-stable-main.md#update-2026-12-30-changelogs).

## 0.1.0.dev0, in development

- **2026-12-30:** `conq photo` saves a photo from the camera board, over its own USB port and with our firmware on it. `--minutes` keeps taking photos and reports restarts. *Desk test:* not yet ([#156](https://github.com/pablot30/open-conqueror/pull/156)).
- **2026-12-29:** `conq line` and `conq calibration`, for line tracking (F6, T5). Protocol 10. *Robot test:* passed on 2026-12-29, over Wi-Fi ([#135](https://github.com/pablot30/open-conqueror/pull/135)).
- **2026-12-29:** `conq test` copies every run to the archive folder named in `CONQ_ARCHIVE` or `conq.local.ini`, so no log is lost (D8). *Robot test:* not needed ([#114](https://github.com/pablot30/open-conqueror/pull/114)).
- **2026-12-29:** `conq turn` and `conq straight`, moves by angle and time (F19). Protocol 9. They wait for the gyro, because opening the USB port restarts the robot. *Robot test:* passed on 2026-12-29 ([#97](https://github.com/pablot30/open-conqueror/pull/97)).
- **2026-12-29:** `conq camera` takes words, such as `left 30 up 20`, because angles are hard to remember. *Robot test:* passed on 2026-12-29, except the ends of the range, which weren't tried ([#105](https://github.com/pablot30/open-conqueror/pull/105)).
- **2026-11-20:** test reports hold no absolute paths, because one had published a home folder's name. *Robot test:* not needed ([#90](https://github.com/pablot30/open-conqueror/pull/90)).
- **2026-11-20:** on Windows, an aborted or reset connection counts as the camera board closing it. *Robot test:* not needed ([#82](https://github.com/pablot30/open-conqueror/pull/82)).
- **2026-11-18:** connects over the robot's own Wi-Fi network with `--port tcp:192.168.4.1`, so the robot can drive free without the dongle (F11, S3). *Robot test:* `heading_hold` and `ultrasonic_ruler` ran over it on 2026-11-20, in the [increment 2 test report](../docs/test-reports/2026-11-20-increment-2/README.md) ([#66](https://github.com/pablot30/open-conqueror/pull/66)).
- **2026-11-16:** works through the Wi-Fi dongle, now parked. *Robot test:* `health` passed over it on 2026-11-16, and `stops` failed because of the link's delays ([notebook](../docs/notebook/2026-11-16-wifi-dongle-latency.md), [#50](https://github.com/pablot30/open-conqueror/pull/50)).
- **2026-11-16:** `conq ir record` and `conq ir listen`, the state of heading hold, and protocol 8, which keeps the link under half full. *Robot test:* passed on 2026-11-20, in the [increment 2 test report](../docs/test-reports/2026-11-20-increment-2/README.md) ([#35](https://github.com/pablot30/open-conqueror/pull/35)).
- **2026-11-15:** the ultrasonic distance in `conq status`, and `--speed` for `conq camera`. *Robot test:* passed on 2026-11-20, in the same report ([#20](https://github.com/pablot30/open-conqueror/pull/20), [#27](https://github.com/pablot30/open-conqueror/pull/27)).
- **2026-11-12:** health, the gyro and `conq camera`. *Robot test:* passed on 2026-11-13 ([#17](https://github.com/pablot30/open-conqueror/pull/17), [#18](https://github.com/pablot30/open-conqueror/pull/18)).
- **2026-11-12:** the first version of the package, with the commands `ports`, `version`, `status`, `drive`, `stop`, `shell` and `test`. It replaces the script `oc.py`. *Robot test:* passed on 2026-11-12, in the [increment 1 test report](../docs/test-reports/2026-11-12-increment-1/README.md) ([#9](https://github.com/pablot30/open-conqueror/pull/9)).
