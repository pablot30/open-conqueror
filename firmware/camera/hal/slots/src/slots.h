// The two app slots in flash. One runs, and an update goes into the other.
#ifndef OC_SLOTS_H
#define OC_SLOTS_H

#include "esp_ota_ops.h"
#include "mbedtls/sha256.h"
#include "updater.h"
#include "usblink.h"

namespace oc {

// Writes updates for the Updater, checked with the keys given.
class SlotWriter : public UpdatePort {
 public:
  explicit SlotWriter(const Keys& keys) : keys_(keys) { mbedtls_sha256_init(&sha_); }
  ~SlotWriter() override { mbedtls_sha256_free(&sha_); }

  bool hasKey() override;
  bool signatureIsGood(const uint8_t header[kHeaderSize], const uint8_t signature[kSignatureSize]) override;
  uint32_t installedNumber() override;
  size_t slotSize() override;
  bool begin(size_t length) override;
  bool write(const uint8_t* data, size_t length) override;
  bool hash(uint8_t out[kHashSize]) override;
  bool finish(uint32_t number) override;
  void abandon() override;

 private:
  const Keys& keys_;
  mbedtls_sha256_context sha_;
  const esp_partition_t* slot_ = nullptr;
  esp_ota_handle_t handle_ = 0;
  bool open_ = false;
};

namespace slots {
int running();      // 0 or 1
bool onTrial();     // this version was just installed and may not stay yet
bool keep();        // it may stay
void goBack();      // restarts into the version before; returns only if that fails
}  // namespace slots

}  // namespace oc

#endif
