#include "esp_camera.h"
#include "esp_psram.h"
#include "imager.h"

namespace oc {

namespace {

// Frames thrown away at the start, while the sensor adjusts to the light.
const int kSettlingFrames = 10;

// NOT confirmed on our board yet: these are the pins of Espressif's ESP32-S3-EYE,
// which many boards with this module and connector share. If they're wrong, the
// sensor isn't found and nothing else happens.
camera_config_t boardConfig() {
  camera_config_t c = {};
  c.pin_pwdn = -1;
  c.pin_reset = -1;
  c.pin_xclk = 15;
  c.pin_sccb_sda = 4;
  c.pin_sccb_scl = 5;
  c.pin_d0 = 11;
  c.pin_d1 = 9;
  c.pin_d2 = 8;
  c.pin_d3 = 10;
  c.pin_d4 = 12;
  c.pin_d5 = 18;
  c.pin_d6 = 17;
  c.pin_d7 = 16;
  c.pin_vsync = 6;
  c.pin_href = 7;
  c.pin_pclk = 13;
  c.xclk_freq_hz = 20000000;
  c.ledc_timer = LEDC_TIMER_0;
  c.ledc_channel = LEDC_CHANNEL_0;
  c.pixel_format = PIXFORMAT_JPEG;
  c.jpeg_quality = 12;  // 0 to 63, lower is better
  c.fb_count = 1;
  c.grab_mode = CAMERA_GRAB_WHEN_EMPTY;
  // A big photo needs the PSRAM. Without it, a small one still fits.
  const bool psram = esp_psram_is_initialized();
  c.frame_size = psram ? FRAMESIZE_SXGA : FRAMESIZE_QVGA;
  c.fb_location = psram ? CAMERA_FB_IN_PSRAM : CAMERA_FB_IN_DRAM;
  return c;
}

}  // namespace

void Imager::begin() {
  const camera_config_t config = boardConfig();
  const esp_err_t error = esp_camera_init(&config);
  if (error != ESP_OK) {
    error_ = error;
    return;
  }
  const sensor_t* sensor = esp_camera_sensor_get();
  sensorId_ = sensor != nullptr ? sensor->id.PID : 0U;
  for (int i = 0; i < kSettlingFrames; ++i) {
    esp_camera_fb_return(esp_camera_fb_get());
  }
  error_ = ESP_OK;  // last: from here on, take() may run
}

Photo Imager::take() {
  if (error_ != ESP_OK) {
    return {nullptr, 0U};
  }
  // The driver fills its one buffer as soon as it's free, so what waits there
  // can be old. Drop it and take the next one.
  esp_camera_fb_return(esp_camera_fb_get());
  camera_fb_t* frame = esp_camera_fb_get();
  frame_ = frame;
  if (frame == nullptr) {
    return {nullptr, 0U};
  }
  return {frame->buf, frame->len};
}

void Imager::release() {
  if (frame_ != nullptr) {
    esp_camera_fb_return(static_cast<camera_fb_t*>(frame_));
    frame_ = nullptr;
  }
}

}  // namespace oc
