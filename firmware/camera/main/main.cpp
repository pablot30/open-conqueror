// The camera board's firmware. Over USB it says who it is, sends photos and takes
// the Wi-Fi password and keys. Over the network, a paired computer can ask who it
// is, send it signed updates, and talk to the robot's UNO through it.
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
#include "network.h"
#include "server.h"
#include "settings.h"
#include "slots.h"
#include "unoline.h"
#include "updater.h"
#include "usblink.h"

namespace {

const int kProtocolVersion = 3;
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

oc::Imager imager;

bool fits(int written, size_t size) { return written > 0 && static_cast<size_t>(written) < size; }

bool formatBoardInfo(char* out, size_t size) {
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
  return oc::formatInfo(info, out, size);
}

// The requests that change nothing, over USB and over the network.
bool answer(oc::Request request, char* out, size_t size) {
  switch (request) {
    case oc::Request::kVersion:
      return fits(snprintf(out, size, "{V,%s,%s,%d}\n", OC_FIRMWARE_VERSION, OC_GIT_COMMIT, kProtocolVersion), size);
    case oc::Request::kInfo:
      return formatBoardInfo(out, size);
    case oc::Request::kNetwork:
      return oc::network::format(out, size);
    case oc::Request::kUpdates: {
      oc::Keys keys;
      const bool paired = oc::settings::loadKeys(&keys);
      return fits(snprintf(out, size, "{B,%d,%d,%lu,%d}\n", oc::slots::running(), oc::slots::onTrial() ? 1 : 0,
                           static_cast<unsigned long>(oc::settings::installedNumber()), paired ? 1 : 0),
                  size);
    }
    default:
      return false;
  }
}

// The settings, which are only taken over USB: whoever holds the cable is the owner.
bool changeWifi(const char* body) {
  oc::WifiSettings wifi;
  return oc::parseWifi(body, &wifi) && oc::settings::saveWifi(wifi) && oc::network::join(wifi);
}

bool changeKeys(const char* body) {
  oc::Keys keys;
  return oc::parseKeys(body, &keys) && oc::settings::saveKeys(keys);
}

void sendPhoto() {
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

void startCamera(void*) {
  imager.begin();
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

  xTaskCreate(startCamera, "camera", 8192, nullptr, 1, nullptr);

  // This board may have restarted while the robot was moving, and whoever could
  // stop it over the network is gone.
  if (oc::unoline::begin()) {
    oc::unoline::stopRobot();
  }

  // If any of this fails, USB still works, and a version on trial goes back.
  if (oc::settings::begin() && oc::network::begin()) {
    oc::WifiSettings wifi;
    if (oc::settings::loadWifi(&wifi)) {
      oc::network::join(wifi);
    }
    memset(&wifi, 0, sizeof wifi);
    oc::server::begin(answer);
  }
  oc::Trial trial(oc::slots::onTrial());
  static oc::MessageReader messages;

  for (;;) {
    uint8_t byte = 0;
    if (usb_serial_jtag_read_bytes(&byte, 1, pdMS_TO_TICKS(20)) == 1 && messages.push(byte)) {
      const oc::Request request = oc::requestIn(messages.body());
      char text[128];
      if (answer(request, text, sizeof text)) {
        sendText(text);
      } else if (request == oc::Request::kPhoto) {
        sendPhoto();
      } else if (request == oc::Request::kWifi) {
        sendText(changeWifi(messages.body()) ? "{W,0}\n" : "{E,2}\n");
      } else if (request == oc::Request::kKeys) {
        sendText(changeKeys(messages.body()) ? "{K,0}\n" : "{E,2}\n");
      } else {
        sendText("{E,1}\n");
      }
      messages.clear();
    }
    switch (trial.update(static_cast<uint32_t>(esp_timer_get_time() / 1000), oc::server::reached())) {
      case oc::Trial::Verdict::kKeep: oc::slots::keep(); break;
      case oc::Trial::Verdict::kGoBack: oc::slots::goBack(); break;
      case oc::Trial::Verdict::kWait: break;
    }
    blink(imager.error() == 0);
  }
}
