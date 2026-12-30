// The computer and the camera board prove to each other that they hold the same
// key, without sending it. No hardware in it.
//
//   board:    {A,<board's random number>}
//   computer: {A,<computer's random number>,<computer's proof>}
//   board:    {A,1,<board's proof>}
//
// A proof is HMAC-SHA256 over who gives it and both random numbers, so an old
// one, or the other side's own, is worth nothing.
#ifndef OC_PAIRING_H
#define OC_PAIRING_H

#include <stddef.h>
#include <stdint.h>

namespace oc {

const size_t kProofSize = 32U;
const size_t kRandomSize = 16U;

// HMAC-SHA256. The board's comes from hal/crypto.
typedef bool (*HmacSha256)(const uint8_t* key, size_t keySize, const uint8_t* data, size_t size,
                           uint8_t out[kProofSize]);

class Pairing {
 public:
  static const size_t kLineSize = 80U;

  // `random` has to be new and unpredictable for every connection.
  Pairing(HmacSha256 hmac, const uint8_t* key, size_t keySize, const uint8_t random[kRandomSize]);

  // Writes the board's first line, ended by a zero.
  void ask(char out[kLineSize]) const;
  // Checks the computer's answer, given without its braces. If it's right, writes
  // the board's own proof. Only the first try counts.
  bool check(const char* body, char out[kLineSize]);
  // A key that only this connection has, and only this direction. For after
  // check() has succeeded.
  enum class Direction : uint8_t { kToBoard, kToComputer };
  bool sessionKey(Direction direction, uint8_t out[kProofSize]) const;

 private:
  bool prove(const char* who, uint8_t out[kProofSize]) const;

  HmacSha256 hmac_;
  const uint8_t* key_;
  size_t keySize_;
  uint8_t random_[kRandomSize];
  uint8_t computers_[kRandomSize] = {};
  bool used_ = false;
  bool proven_ = false;
};

}  // namespace oc

#endif
