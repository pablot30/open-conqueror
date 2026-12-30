#include "updater.h"

#include <string.h>

namespace oc {

namespace {
const uint8_t kFormat = 1U;
const uint8_t kCameraBoard = 1U;
const uint32_t kThisRobot = 1U;

uint32_t number(const uint8_t* data, size_t size) {
  uint32_t value = 0U;
  for (size_t i = size; i > 0U; --i) {
    value = (value << 8U) | data[i - 1U];
  }
  return value;
}
}  // namespace

Updater::~Updater() {
  if (open_) {
    port_.abandon();
  }
}

UpdateResult Updater::fail(UpdateResult result) {
  if (open_) {
    port_.abandon();
  }
  open_ = false;
  remaining_ = 0U;
  return result;
}

UpdateResult Updater::begin(const uint8_t start[kPackageStart]) {
  fail(UpdateResult::kOk);  // forgets an update that was under way
  if (!port_.hasKey()) {
    return UpdateResult::kNoKey;
  }
  if (memcmp(start, "OCPK", 4U) != 0 || start[4] != kFormat) {
    return UpdateResult::kNotAPackage;
  }
  // The signature comes before anything else the header says.
  if (!port_.signatureIsGood(start, start + kHeaderSize)) {
    return UpdateResult::kBadSignature;
  }
  if (start[5] != kCameraBoard || number(start + 6, 2U) != kThisRobot) {
    return UpdateResult::kWrongPart;
  }
  number_ = number(start + 8, 4U);
  // The same number again is fine: it's the same firmware.
  if (number_ < port_.installedNumber()) {
    return UpdateResult::kOlder;
  }
  const size_t length = number(start + 12, 4U);
  if (length == 0U || length > port_.slotSize()) {
    return UpdateResult::kTooBig;
  }
  memcpy(expected_, start + 16, sizeof expected_);
  open_ = true;
  if (!port_.begin(length)) {
    return fail(UpdateResult::kFlashFailed);
  }
  remaining_ = length;
  return UpdateResult::kOk;
}

UpdateResult Updater::add(const uint8_t* data, size_t length) {
  if (!open_ || length > remaining_) {
    return fail(UpdateResult::kDamaged);
  }
  if (!port_.write(data, length)) {
    return fail(UpdateResult::kFlashFailed);
  }
  remaining_ -= length;
  return UpdateResult::kOk;
}

UpdateResult Updater::finish() {
  uint8_t found[kHashSize];
  if (!open_ || remaining_ != 0U) {
    return fail(UpdateResult::kDamaged);
  }
  if (!port_.hash(found)) {
    return fail(UpdateResult::kFlashFailed);
  }
  if (memcmp(found, expected_, sizeof found) != 0) {
    return fail(UpdateResult::kDamaged);
  }
  if (!port_.finish(number_)) {
    return fail(UpdateResult::kFlashFailed);
  }
  open_ = false;
  return UpdateResult::kOk;
}

Trial::Verdict Trial::update(uint32_t uptimeMs, bool computerReachedUs) {
  if (!onTrial_ || (!computerReachedUs && uptimeMs < kLimitMs)) {
    return Verdict::kWait;
  }
  onTrial_ = false;
  return computerReachedUs ? Verdict::kKeep : Verdict::kGoBack;
}

}  // namespace oc
