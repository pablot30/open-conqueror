// Decides whether an update may be installed (S12, D3), and whether a new version
// may stay. No hardware in it: flash, keys and hashes come in through UpdatePort.
#ifndef OC_UPDATER_H
#define OC_UPDATER_H

#include <stddef.h>
#include <stdint.h>

namespace oc {

// A package is a header, its signature, and then the firmware. Numbers are little-endian.
//
//    0  "OCPK"
//    4  format, 1 byte: 1
//    5  part, 1 byte: 1 is the camera board's firmware (2 is kept for the UNO's)
//    6  robot, 2 bytes: 1 is the ELEGOO Conqueror with an ESP32-S3 camera board
//    8  number, 4 bytes: a newer update has a higher one
//   12  length of the firmware, 4 bytes
//   16  SHA-256 of the firmware, 32 bytes
//   48  version, 24 bytes of text, filled up with zeros
//   72  zeros up to 128
//  128  ECDSA P-256 signature over the SHA-256 of bytes 0 to 127: r and s, 32 bytes each
const size_t kHeaderSize = 128U;
const size_t kSignatureSize = 64U;
const size_t kPackageStart = kHeaderSize + kSignatureSize;
const size_t kHashSize = 32U;

enum class UpdateResult : uint8_t {
  kOk = 0,
  kNotAPackage = 1,
  kWrongPart = 2,        // for another board or robot
  kBadSignature = 3,     // not signed with our key, or changed since
  kOlder = 4,            // a lower number than what's installed
  kTooBig = 5,
  kDamaged = 6,          // the firmware isn't the one that was signed
  kFlashFailed = 7,
  kNoKey = 8,            // no key to check signatures with: pair over USB first
};

class UpdatePort {
 public:
  virtual ~UpdatePort() {}
  virtual bool hasKey() = 0;
  virtual bool signatureIsGood(const uint8_t header[kHeaderSize], const uint8_t signature[kSignatureSize]) = 0;
  virtual uint32_t installedNumber() = 0;
  virtual size_t slotSize() = 0;
  // Prepares the slot that isn't running. The running one is never touched.
  virtual bool begin(size_t length) = 0;
  virtual bool write(const uint8_t* data, size_t length) = 0;
  // The hash of everything written since begin().
  virtual bool hash(uint8_t out[kHashSize]) = 0;
  // Makes the new firmware start next, on trial, and remembers its number.
  virtual bool finish(uint32_t number) = 0;
  virtual void abandon() = 0;
};

class Updater {
 public:
  explicit Updater(UpdatePort& port) : port_(port) {}
  ~Updater();

  // Takes the header and signature. Nothing is written unless they're right.
  UpdateResult begin(const uint8_t start[kPackageStart]);
  // Takes the next piece of the firmware.
  UpdateResult add(const uint8_t* data, size_t length);
  // Bytes still to come.
  size_t remaining() const { return remaining_; }
  // Call when nothing remains. Only kOk changes what starts next.
  UpdateResult finish();

 private:
  UpdateResult fail(UpdateResult result);

  UpdatePort& port_;
  bool open_ = false;
  size_t remaining_ = 0U;
  uint32_t number_ = 0U;
  uint8_t expected_[kHashSize] = {};
};

// A new version starts on trial. It may stay once a paired computer has reached it,
// because that shows the next update can arrive too. If none does in time, or it
// restarts before that, the last version comes back.
class Trial {
 public:
  enum class Verdict : uint8_t { kWait, kKeep, kGoBack };

  explicit Trial(bool onTrial) : onTrial_(onTrial) {}
  bool onTrial() const { return onTrial_; }
  // kKeep and kGoBack are returned once.
  Verdict update(uint32_t uptimeMs, bool computerReachedUs);

  static const uint32_t kLimitMs = 180000U;

 private:
  bool onTrial_;
};

}  // namespace oc

#endif
