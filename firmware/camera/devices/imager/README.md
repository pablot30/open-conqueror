# imager

**Layer:** devices. **Version:** in `library.properties`.

Starts the image sensor and takes photos, through Espressif's [esp32-camera](https://github.com/espressif/esp32-camera) driver. Photos are JPEGs of 1280 by 1024 pixels, compressed by the sensor itself. Without PSRAM they shrink to 320 by 240.

**The pins aren't confirmed on our board.** They're the ones of Espressif's ESP32-S3-EYE. With the wrong pins the sensor isn't found, and the firmware says so.

| | |
|---|---|
| **Requirements** | None yet. It's the first step towards F12 |
| **Interface** | `Imager::begin()`, `take()`, `release()`, `sensorId()`, `error()` |
| **Unit tests** | None: it's all hardware. The desk test in the [firmware's README](../../README.md#desk-test) covers it |
