#include "pairing.h"

#include <stdio.h>
#include <string.h>

#include "usblink.h"

namespace oc {

namespace {
const char kComputer[] = "open-conqueror computer 1";
const char kBoard[] = "open-conqueror board 1";

// Takes the same time wherever the first difference is.
bool same(const uint8_t* a, const uint8_t* b, size_t size) {
  uint8_t difference = 0U;
  for (size_t i = 0; i < size; ++i) {
    difference = static_cast<uint8_t>(difference | (a[i] ^ b[i]));
  }
  return difference == 0U;
}
}  // namespace

Pairing::Pairing(HmacSha256 hmac, const uint8_t* key, size_t keySize, const uint8_t random[kRandomSize])
    : hmac_(hmac), key_(key), keySize_(keySize) {
  memcpy(random_, random, kRandomSize);
}

void Pairing::ask(char out[kLineSize]) const {
  char hex[2U * kRandomSize + 1U];
  toHex(random_, kRandomSize, hex);
  snprintf(out, kLineSize, "{A,%s}\n", hex);
}

bool Pairing::prove(const char* who, const uint8_t computers[kRandomSize], uint8_t out[kProofSize]) const {
  uint8_t data[64];
  const size_t length = strlen(who);
  static_assert(sizeof kComputer - 1U + 2U * kRandomSize <= sizeof data, "the proof's text has to fit");
  static_assert(sizeof kBoard <= sizeof kComputer, "the proof's text has to fit");
  memcpy(data, who, length);
  memcpy(data + length, random_, kRandomSize);
  memcpy(data + length + kRandomSize, computers, kRandomSize);
  return hmac_(key_, keySize_, data, length + 2U * kRandomSize, out);
}

bool Pairing::check(const char* body, char out[kLineSize]) {
  const size_t randomHex = 2U * kRandomSize;
  const size_t proofHex = 2U * kProofSize;
  uint8_t computers[kRandomSize];
  uint8_t theirs[kProofSize];
  uint8_t right[kProofSize];
  if (used_) {
    return false;
  }
  used_ = true;
  if (strlen(body) != 3U + randomHex + proofHex || strncmp(body, "A,", 2U) != 0 || body[2U + randomHex] != ',' ||
      !fromHex(body + 2, randomHex, computers, sizeof computers) ||
      !fromHex(body + 3U + randomHex, proofHex, theirs, sizeof theirs) || !prove(kComputer, computers, right) ||
      !same(theirs, right, sizeof right) || !prove(kBoard, computers, right)) {
    return false;
  }
  char hex[2U * kProofSize + 1U];
  toHex(right, sizeof right, hex);
  snprintf(out, kLineSize, "{A,1,%s}\n", hex);
  return true;
}

}  // namespace oc
