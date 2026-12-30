#include <string.h>

#include <vector>

#include "check.h"
#include "updater.h"

using oc::Trial;
using oc::Updater;
using oc::UpdateResult;

namespace {

typedef std::vector<uint8_t> Bytes;

// Stands in for the flash and the cryptography: a "signature" is the header's sum
// and a "hash" the firmware's. The real ones run in the emulator (tests/emulator).
class FakePort : public oc::UpdatePort {
 public:
  bool key = true;
  uint32_t installed = 100U;
  bool beginFails = false;
  bool writeFails = false;
  bool finishFails = false;

  int begun = 0;
  int abandoned = 0;
  Bytes written;
  uint32_t finished = 0U;  // the number that would start next, 0: none

  static uint8_t sum(const uint8_t* data, size_t size) {
    uint8_t total = 7U;
    for (size_t i = 0; i < size; ++i) {
      total = static_cast<uint8_t>(total * 31U + data[i]);
    }
    return total;
  }

  bool hasKey() override { return key; }
  bool signatureIsGood(const uint8_t* header, const uint8_t* signature) override {
    return signature[0] == sum(header, oc::kHeaderSize);
  }
  uint32_t installedNumber() override { return installed; }
  size_t slotSize() override { return 5000U; }
  bool begin(size_t) override {
    ++begun;
    written.clear();
    return !beginFails;
  }
  bool write(const uint8_t* data, size_t length) override {
    written.insert(written.end(), data, data + length);
    return !writeFails;
  }
  bool hash(uint8_t* out) override {
    memset(out, sum(written.data(), written.size()), oc::kHashSize);
    return true;
  }
  bool finish(uint32_t number) override {
    if (!finishFails) {
      finished = number;
    }
    return !finishFails;
  }
  void abandon() override { ++abandoned; }
};

Bytes firmware(size_t length = 3000U) {
  Bytes data(length);
  for (size_t i = 0; i < length; ++i) {
    data[i] = static_cast<uint8_t>(i * 7U);
  }
  return data;
}

void sign(Bytes& start) { start[oc::kHeaderSize] = FakePort::sum(start.data(), oc::kHeaderSize); }

Bytes package(const Bytes& data, uint32_t number = 101U) {
  Bytes start(oc::kPackageStart, 0U);
  memcpy(start.data(), "OCPK", 4U);
  start[4] = 1U;
  start[5] = 1U;
  start[6] = 1U;
  for (size_t i = 0; i < 4U; ++i) {
    start[8U + i] = static_cast<uint8_t>(number >> (8U * i));
    start[12U + i] = static_cast<uint8_t>(static_cast<uint32_t>(data.size()) >> (8U * i));
  }
  memset(&start[16], FakePort::sum(data.data(), data.size()), oc::kHashSize);
  sign(start);
  return start;
}

UpdateResult send(Updater& updater, const Bytes& start, const Bytes& data) {
  UpdateResult result = updater.begin(start.data());
  for (size_t at = 0; result == UpdateResult::kOk && at < data.size(); at += 1000U) {
    const size_t length = data.size() - at < 1000U ? data.size() - at : 1000U;
    result = updater.add(&data[at], length);
  }
  return result == UpdateResult::kOk ? updater.finish() : result;
}

void installsASignedUpdate() {  // D3
  FakePort port;
  Updater updater(port);
  const Bytes data = firmware();
  CHECK(send(updater, package(data), data) == UpdateResult::kOk);
  CHECK(port.written == data);
  CHECK(port.finished == 101U);
  CHECK(port.abandoned == 0);
}

void takesTheSameNumberAgain() {
  FakePort port;
  Updater updater(port);
  const Bytes data = firmware();
  CHECK(send(updater, package(data, 100U), data) == UpdateResult::kOk);
}

// S12: none of these writes a byte.
void refusesBeforeWriting(const Bytes& start, UpdateResult expected, bool key = true) {
  FakePort port;
  port.key = key;
  Updater updater(port);
  CHECK(updater.begin(start.data()) == expected);
  CHECK(port.begun == 0);
  const uint8_t byte = 0U;
  CHECK(updater.add(&byte, 1U) != UpdateResult::kOk);
  CHECK(updater.finish() != UpdateResult::kOk);
  CHECK(port.written.empty() && port.finished == 0U);
}

void refusesWhatIsNotOurs() {  // S12
  const Bytes good = package(firmware());
  refusesBeforeWriting(good, UpdateResult::kNoKey, false);
  refusesBeforeWriting(Bytes(oc::kPackageStart, 0U), UpdateResult::kNotAPackage);
  refusesBeforeWriting(package(firmware(), 99U), UpdateResult::kOlder);
  refusesBeforeWriting(package(firmware(5001U)), UpdateResult::kTooBig);
  refusesBeforeWriting(package(Bytes()), UpdateResult::kTooBig);
  for (size_t at = 5; at < oc::kHeaderSize; ++at) {  // any change after signing
    Bytes changed = good;
    changed[at] = static_cast<uint8_t>(changed[at] ^ 1U);
    refusesBeforeWriting(changed, UpdateResult::kBadSignature);
  }
  for (size_t at = 4; at < 8U; ++at) {  // signed, but for something else
    Bytes other = good;
    other[at] = static_cast<uint8_t>(other[at] + 1U);
    sign(other);
    refusesBeforeWriting(other, at == 4U ? UpdateResult::kNotAPackage : UpdateResult::kWrongPart);
  }
}

void refusesAChangedFirmware() {  // S12
  FakePort port;
  Updater updater(port);
  Bytes data = firmware();
  const Bytes start = package(data);
  data[2999] = static_cast<uint8_t>(data[2999] ^ 1U);
  CHECK(send(updater, start, data) == UpdateResult::kDamaged);
  CHECK(port.finished == 0U && port.abandoned == 1);
}

void refusesTooLittleAndTooMuch() {
  FakePort port;
  Updater updater(port);
  const Bytes data = firmware();
  CHECK(updater.begin(package(data).data()) == UpdateResult::kOk);
  CHECK(updater.add(data.data(), 2999U) == UpdateResult::kOk);
  CHECK(updater.finish() == UpdateResult::kDamaged);
  CHECK(updater.begin(package(data).data()) == UpdateResult::kOk);
  CHECK(updater.add(data.data(), 3000U) == UpdateResult::kOk);
  CHECK(updater.add(data.data(), 1U) == UpdateResult::kDamaged);
  CHECK(updater.finish() == UpdateResult::kDamaged);
  CHECK(port.finished == 0U && port.abandoned == 2);
}

void saysWhenTheFlashFails() {
  const Bytes data = firmware();
  for (int step = 0; step < 3; ++step) {
    FakePort port;
    port.beginFails = step == 0;
    port.writeFails = step == 1;
    port.finishFails = step == 2;
    Updater updater(port);
    CHECK(send(updater, package(data), data) == UpdateResult::kFlashFailed);
    CHECK(port.finished == 0U && port.abandoned == 1);
  }
}

void aBrokenConnectionLeavesNothing() {
  FakePort port;
  const Bytes data = firmware();
  {
    Updater updater(port);
    CHECK(updater.begin(package(data).data()) == UpdateResult::kOk);
    CHECK(updater.add(data.data(), 1000U) == UpdateResult::kOk);
  }
  CHECK(port.abandoned == 1 && port.finished == 0U);
}

void aNewVersionStaysOnlyIfItIsReached() {  // D3
  Trial reached(true);
  CHECK(reached.update(1000U, false) == Trial::Verdict::kWait);
  CHECK(reached.update(2000U, true) == Trial::Verdict::kKeep);
  CHECK(reached.update(Trial::kLimitMs * 2U, false) == Trial::Verdict::kWait);  // for good
  Trial lost(true);
  CHECK(lost.update(Trial::kLimitMs - 1U, false) == Trial::Verdict::kWait);
  CHECK(lost.update(Trial::kLimitMs, false) == Trial::Verdict::kGoBack);
  Trial old(false);
  CHECK(old.update(Trial::kLimitMs * 2U, false) == Trial::Verdict::kWait);
}

}  // namespace

void runUnitTests() {
  installsASignedUpdate();
  takesTheSameNumberAgain();
  refusesWhatIsNotOurs();
  refusesAChangedFirmware();
  refusesTooLittleAndTooMuch();
  saysWhenTheFlashFails();
  aBrokenConnectionLeavesNothing();
  aNewVersionStaysOnlyIfItIsReached();
}
