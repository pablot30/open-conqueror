#include <string.h>

#include "nvs.h"
#include "nvs_flash.h"
#include "settings.h"

namespace oc {
namespace settings {

namespace {
const char kNamespace[] = "conqueror";
const char kWifi[] = "wifi";
const char kKeys[] = "keys";
const char kInstalled[] = "installed";
const char kTrial[] = "trial";

bool load(const char* name, void* out, size_t size) {
  nvs_handle_t nvs;
  size_t found = size;
  bool ok = false;
  if (nvs_open(kNamespace, NVS_READONLY, &nvs) == ESP_OK) {
    ok = nvs_get_blob(nvs, name, out, &found) == ESP_OK && found == size;
    nvs_close(nvs);
  }
  if (!ok) {
    memset(out, 0, size);
  }
  return ok;
}

bool save(const char* name, const void* data, size_t size) {
  nvs_handle_t nvs;
  if (nvs_open(kNamespace, NVS_READWRITE, &nvs) != ESP_OK) {
    return false;
  }
  const bool ok = nvs_set_blob(nvs, name, data, size) == ESP_OK && nvs_commit(nvs) == ESP_OK;
  nvs_close(nvs);
  return ok;
}

bool saveNumber(const char* name, uint32_t number) { return save(name, &number, sizeof number); }
}  // namespace

bool begin() {
  const esp_err_t error = nvs_flash_init();
  if (error == ESP_ERR_NVS_NO_FREE_PAGES || error == ESP_ERR_NVS_NEW_VERSION_FOUND) {
    return nvs_flash_erase() == ESP_OK && nvs_flash_init() == ESP_OK;
  }
  return error == ESP_OK;
}

bool loadWifi(WifiSettings* out) { return load(kWifi, out, sizeof *out); }
bool saveWifi(const WifiSettings& wifi) { return save(kWifi, &wifi, sizeof wifi); }
bool loadKeys(Keys* out) { return load(kKeys, out, sizeof *out); }
bool saveKeys(const Keys& keys) { return saveNumber(kInstalled, 0U) && save(kKeys, &keys, sizeof keys); }

uint32_t installedNumber() {
  uint32_t number = 0U;
  load(kInstalled, &number, sizeof number);
  return number;
}

bool saveTrialNumber(uint32_t number) { return saveNumber(kTrial, number); }

bool keepTrialNumber() {
  uint32_t number = 0U;
  return load(kTrial, &number, sizeof number) && saveNumber(kInstalled, number);
}

}  // namespace settings
}  // namespace oc
