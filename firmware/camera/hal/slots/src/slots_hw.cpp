#include "crypto.h"
#include "settings.h"
#include "slots.h"

namespace oc {

bool SlotWriter::hasKey() { return keys_.updates[0] == 0x04U; }

bool SlotWriter::signatureIsGood(const uint8_t header[kHeaderSize], const uint8_t signature[kSignatureSize]) {
  return crypto::signatureIsGood(keys_.updates, header, kHeaderSize, signature);
}

uint32_t SlotWriter::installedNumber() { return settings::installedNumber(); }

size_t SlotWriter::slotSize() {
  const esp_partition_t* slot = esp_ota_get_next_update_partition(nullptr);
  return slot != nullptr ? slot->size : 0U;
}

bool SlotWriter::begin(size_t) {
  slot_ = esp_ota_get_next_update_partition(nullptr);
  // Erases as it goes, so there's no long silence before the first byte.
  open_ = slot_ != nullptr && esp_ota_begin(slot_, OTA_WITH_SEQUENTIAL_WRITES, &handle_) == ESP_OK;
  return open_ && mbedtls_sha256_starts(&sha_, 0) == 0;
}

bool SlotWriter::write(const uint8_t* data, size_t length) {
  return mbedtls_sha256_update(&sha_, data, length) == 0 && esp_ota_write(handle_, data, length) == ESP_OK;
}

bool SlotWriter::hash(uint8_t out[kHashSize]) { return mbedtls_sha256_finish(&sha_, out) == 0; }

bool SlotWriter::finish(uint32_t number) {
  open_ = false;  // esp_ota_end() closes it, whatever it returns
  // esp_ota_end() reads the slot back and checks the image's own checksum.
  return esp_ota_end(handle_) == ESP_OK && settings::saveTrialNumber(number) &&
         esp_ota_set_boot_partition(slot_) == ESP_OK;
}

void SlotWriter::abandon() {
  if (open_) {
    esp_ota_abort(handle_);
    open_ = false;
  }
}

namespace slots {

int running() {
  const esp_partition_t* slot = esp_ota_get_running_partition();
  return slot != nullptr && slot->subtype == ESP_PARTITION_SUBTYPE_APP_OTA_1 ? 1 : 0;
}

bool onTrial() {
  esp_ota_img_states_t state;
  return esp_ota_get_state_partition(esp_ota_get_running_partition(), &state) == ESP_OK &&
         state == ESP_OTA_IMG_PENDING_VERIFY;
}

// The number first: if the power fails in between, the version before comes back
// and the same update can be sent again.
bool keep() { return settings::keepTrialNumber() && esp_ota_mark_app_valid_cancel_rollback() == ESP_OK; }

void goBack() { esp_ota_mark_app_invalid_rollback_and_reboot(); }

}  // namespace slots
}  // namespace oc
