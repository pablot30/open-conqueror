# Changelog: camera board

One changelog for the whole camera board firmware, its units included. The newest change is on top. The rules are in [decision 0012](../../docs/decisions/0012-versions-and-a-stable-main.md#update-2026-12-30-changelogs).

## 0.1.0-dev, in development

- **2026-12-31, driving through the board:** a paired computer talks to the UNO through it (F18), because the factory firmware lets anyone on its network drive. Every message carries a proof, late commands are dropped, and the robot stops when the computer or the board goes away (S3, S11). Protocol 3. usblink 0.3.0, pairing 0.2.0, server 0.2.0, and the first versions of bridge and unoline. *Robot test:* not yet, only rehearsed in an emulator with a simulated robot ([#190](https://github.com/pablot30/open-conqueror/issues/190)).
- **2026-12-31, Wi-Fi and signed updates:** the board joins a Wi-Fi network, and a paired computer can send it signed updates of itself (D3, S11, S12). A version that crashes or can't be reached is undone. Protocol 2. usblink 0.2.0, and the first versions of pairing, updater, server, settings, crypto, slots and network. *Desk test:* not yet, only rehearsed in an emulator without Wi-Fi ([#174](https://github.com/pablot30/open-conqueror/issues/174)).
- **2026-12-30, usblink 0.1.0 and imager 0.1.0:** the first version. It reports its version, memory and image sensor over USB, and sends photos. It's the first step towards flashing both boards over Wi-Fi ([decision 0018](../../docs/decisions/0018-camera-board-in-parallel.md)). *Desk test:* not yet: a photo, 10 minutes without a restart, and the factory firmware restored ([#156](https://github.com/pablot30/open-conqueror/pull/156)).
