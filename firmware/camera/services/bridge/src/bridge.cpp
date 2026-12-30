#include "bridge.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

namespace oc {

namespace {

// Reads digits up to a comma, which it skips. False if that isn't what's there.
bool number(const char** text, uint32_t* out) {
  const char* c = *text;
  uint32_t value = 0U;
  int digits = 0;
  while (*c >= '0' && *c <= '9' && digits < 9) {
    value = value * 10U + static_cast<uint32_t>(*c - '0');
    ++c;
    ++digits;
  }
  if (digits == 0 || *c != ',') {
    return false;
  }
  *text = c + 1;
  *out = value;
  return true;
}

bool isPlainText(const char* text) {
  for (; *text != '\0'; ++text) {
    if (*text < ' ' || *text > '~') {
      return false;
    }
  }
  return true;
}

bool same(const char* a, const char* b, size_t length) {
  uint8_t difference = 0U;
  for (size_t i = 0; i < length; ++i) {
    difference = static_cast<uint8_t>(difference | (a[i] ^ b[i]));
  }
  return difference == 0U;
}

}  // namespace

Bridge::Bridge(HmacSha256 hmac, const uint8_t toBoard[kProofSize], const uint8_t toComputer[kProofSize],
               BridgePort& port, uint32_t nowMs)
    : hmac_(hmac), port_(port), heardMs_(nowMs) {
  memcpy(toBoard_, toBoard, sizeof toBoard_);
  memcpy(toComputer_, toComputer, sizeof toComputer_);
  beat(nowMs);
}

Bridge::~Bridge() { port_.stopRobot(); }

bool Bridge::tag(const uint8_t* key, uint64_t number, const char* text, char out[kTagHex + 1U]) const {
  uint8_t data[8U + 220U];
  uint8_t proof[kProofSize];
  const size_t length = strlen(text);
  if (length > sizeof data - 8U) {
    return false;
  }
  for (size_t i = 0; i < 8U; ++i) {
    data[i] = static_cast<uint8_t>(number >> (56U - 8U * i));
  }
  memcpy(data + 8, text, length);
  if (!hmac_(key, kProofSize, data, 8U + length, proof)) {
    return false;
  }
  toHex(proof, kTagHex / 2U, out);
  return true;
}

bool Bridge::send(const char* text) {
  char hex[kTagHex + 1U];
  char line[kTagHex + kMaxMessage + 8U];
  if (!tag(toComputer_, sent_, text, hex)) {
    return false;
  }
  const int length = snprintf(line, sizeof line, "{%s,%s}", hex, text);
  // A message that isn't sent doesn't use up a number.
  if (length <= 0 || static_cast<size_t>(length) >= sizeof line ||
      !port_.toComputer(line, static_cast<size_t>(length))) {
    return false;
  }
  ++sent_;
  return true;
}

void Bridge::beat(uint32_t nowMs) {
  char text[32];
  lastBeatMs_ = nowMs;
  snprintf(text, sizeof text, "B,%" PRIu32 ",%" PRIu32, beats_ + 1U, late_);
  if (send(text)) {
    ++beats_;
    beatAtMs_[beats_ % kBeatsKept] = nowMs;
  }
}

bool Bridge::isFresh(uint32_t beat, uint32_t nowMs) const {
  return beat != 0U && beat <= beats_ && beats_ - beat < kBeatsKept &&
         nowMs - beatAtMs_[beat % kBeatsKept] <= kFreshMs;
}

void Bridge::fromComputer(uint8_t byte, uint32_t nowMs) {
  if (over_ || !computer_.push(byte)) {
    return;
  }
  const char* body = computer_.body();
  char right[kTagHex + 1U];
  if (strlen(body) <= kTagHex || body[kTagHex] != ',' || !tag(toBoard_, received_, body + kTagHex + 1U, right) ||
      !same(body, right, kTagHex)) {
    over_ = true;
    return;
  }
  ++received_;
  deliver(body + kTagHex + 1U, nowMs);
}

void Bridge::deliver(const char* text, uint32_t nowMs) {
  uint32_t beat = 0U;
  if (!number(&text, &beat) || strlen(text) > kMaxMessage || !isPlainText(text)) {
    over_ = true;
    return;
  }
  const bool fresh = isFresh(beat, nowMs);
  if (fresh) {
    heardMs_ = nowMs;
  }
  if (strcmp(text, "S") == 0) {
    port_.stopRobot();  // a stop is never too late
    return;
  }
  if (text[0] == '\0') {
    return;
  }
  if (!fresh) {
    ++late_;
    return;
  }
  // The UNO's bootloader listens on this same line. Only the board itself will
  // ask for it, once it can also write the firmware (C5).
  if (text[0] == 'U') {
    return;
  }
  char line[kMaxMessage + 3U];
  const int length = snprintf(line, sizeof line, "{%s}", text);
  if (!port_.toUno(line, static_cast<size_t>(length))) {
    ++late_;  // it would wait behind others
  }
}

void Bridge::fromUno(uint8_t byte) {
  if (over_ || !uno_.push(byte)) {
    return;
  }
  const char* body = uno_.body();
  const size_t length = strlen(body);
  char text[kMaxMessage + 3U] = "U,";
  if (length > 0U && length <= kMaxMessage && isPlainText(body)) {
    memcpy(text + 2, body, length + 1U);
    send(text);  // without room it's lost, as on a slow link
  }
}

bool Bridge::update(uint32_t nowMs) {
  if (nowMs - heardMs_ > kSilenceMs) {
    over_ = true;
  }
  if (!over_ && nowMs - lastBeatMs_ >= kBeatMs) {
    beat(nowMs);
  }
  return !over_;
}

}  // namespace oc
