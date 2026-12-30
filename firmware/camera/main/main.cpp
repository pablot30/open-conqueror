// The camera board's firmware (issue #153). First step: over USB, on the desk,
// it says who it is and sends photos. It doesn't touch the pins that go to the
// robot's UNO.
#include <stdio.h>
#include <string.h>

#include "build_info.h"
#include "driver/gpio.h"
#include "driver/usb_serial_jtag.h"
#include "esp_flash.h"
#include "esp_psram.h"
#include "esp_rom_crc.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "imager.h"
#include "usblink.h"

namespace {

const int kProtocolVersion = 1;
const gpio_num_t kLedPin = GPIO_NUM_46;
const uint32_t kBlinkMs = 500U;       // the firmware is running
const uint32_t kFastBlinkMs = 100U;   // and the camera hasn't started
const uint32_t kSendTimeoutMs = 1000U;

// Sends everything, or gives up if the computer stops reading.
bool sendBytes(const uint8_t* data, size_t length) {
  size_t sent = 0;
  while (sent < length) {
    const int n = usb_serial_jtag_write_bytes(data + sent, length - sent, pdMS_TO_TICKS(kSendTimeoutMs));
    if (n <= 0) {
      return false;
    }
    sent += static_cast<size_t>(n);
  }
  return true;
}

void sendText(const char* text) {
  sendBytes(reinterpret_cast<const uint8_t*>(text), strlen(text));
}

void sendVersion() {
  char text[96];
  snprintf(text, sizeof text, "{V,%s,%s,%d}\n", OC_FIRMWARE_VERSION, OC_GIT_COMMIT, kProtocolVersion);
  sendText(text);
}

void sendInfo(const oc::Imager& imager) {
  uint32_t flash = 0;
  if (esp_flash_get_size(nullptr, &flash) != ESP_OK) {
    flash = 0;
  }
  oc::BoardInfo info;
  info.uptimeMs = static_cast<uint32_t>(esp_timer_get_time() / 1000);
  info.resetReason = static_cast<int>(esp_reset_reason());
  info.flashBytes = flash;
  info.psramBytes = esp_psram_is_initialized() ? static_cast<uint32_t>(esp_psram_get_size()) : 0U;
  info.sensorId = imager.sensorId();
  info.cameraError = imager.error();
  info.freeHeap = esp_get_minimum_free_heap_size();
  char text[128];
  if (oc::formatInfo(info, text, sizeof text)) {
    sendText(text);
  }
}

void sendPhoto(oc::Imager& imager) {
  const oc::Photo photo = imager.take();
  const uint32_t crc = photo.data != nullptr ? esp_rom_crc32_le(0, photo.data, photo.length) : 0U;
  char text[48];
  if (oc::formatPhotoHeader(static_cast<uint32_t>(photo.length), crc, text, sizeof text)) {
    sendText(text);
    if (photo.data != nullptr) {
      sendBytes(photo.data, photo.length);
    }
  }
  imager.release();
}

void startCamera(void* imager) {
  static_cast<oc::Imager*>(imager)->begin();
  vTaskDelete(nullptr);
}

void blink(bool cameraOk) {
  static bool on = false;
  static uint32_t last = 0;
  const uint32_t now = static_cast<uint32_t>(esp_timer_get_time() / 1000);
  if (now - last >= (cameraOk ? kBlinkMs : kFastBlinkMs)) {
    last = now;
    on = !on;
    gpio_set_level(kLedPin, on ? 1U : 0U);
  }
}

}  // namespace

extern "C" void app_main() {
  usb_serial_jtag_driver_config_t usb = {};
  usb.tx_buffer_size = 4096;
  usb.rx_buffer_size = 256;
  ESP_ERROR_CHECK(usb_serial_jtag_driver_install(&usb));
  gpio_reset_pin(kLedPin);
  gpio_set_direction(kLedPin, GPIO_MODE_OUTPUT);

  static oc::Imager imager;
  xTaskCreate(startCamera, "camera", 8192, &imager, 1, nullptr);
  static oc::RequestReader requests;

  for (;;) {
    uint8_t byte = 0;
    if (usb_serial_jtag_read_bytes(&byte, 1, pdMS_TO_TICKS(20)) == 1) {
      switch (requests.push(byte)) {
        case oc::Request::kVersion: sendVersion(); break;
        case oc::Request::kInfo: sendInfo(imager); break;
        case oc::Request::kPhoto: sendPhoto(imager); break;
        case oc::Request::kUnknown: sendText("{E,1}\n"); break;
        case oc::Request::kNone: break;
      }
    }
    blink(imager.error() == 0);
  }
}
