# Changelog: camera board

One changelog for the whole camera board firmware, its units included. The newest change is on top. The rules are in [decision 0012](../../docs/decisions/0012-versions-and-a-stable-main.md#update-2026-12-30-changelogs).

## 0.1.0-dev, in development

- **2026-12-30, unoflash 0.1.0:** writes new firmware to the UNO through its factory bootloader, and finishes an interrupted update, so the UNO can be updated without a cable (D2). Nothing calls it yet. *Robot test:* not yet, only rehearsed in a simulator ([#167](https://github.com/pablot30/open-conqueror/issues/167)).
- **2026-12-30, usblink 0.1.0 and imager 0.1.0:** the first version. It reports its version, memory and image sensor over USB, and sends photos. It's the first step towards flashing both boards over Wi-Fi ([decision 0018](../../docs/decisions/0018-camera-board-in-parallel.md)). *Desk test:* not yet: a photo, 10 minutes without a restart, and the factory firmware restored ([#156](https://github.com/pablot30/open-conqueror/pull/156)).
