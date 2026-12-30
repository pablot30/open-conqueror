#include "usblink.h"

#include <inttypes.h>
#include <stdio.h>
#include <string.h>

namespace oc {

bool MessageReader::push(uint8_t byte) {
  const char c = static_cast<char>(byte);
  if (c == '{') {
    clear();
    inside_ = true;
    return false;
  }
  if (!inside_) {
    return false;
  }
  if (c != '}') {
    if (length_ < kMaxBody) {
      body_[length_++] = c;
    } else {
      tooLong_ = true;
    }
    return false;
  }
  inside_ = false;
  body_[tooLong_ ? 0U : length_] = '\0';
  return true;
}

void MessageReader::clear() {
  memset(body_, 0, sizeof body_);
  length_ = 0U;
  inside_ = false;
  tooLong_ = false;
}

Request requestIn(const char* body) {
  if (body[0] == '\0' || (body[1] != '\0' && body[1] != ',')) {
    return Request::kUnknown;
  }
  const bool alone = body[1] == '\0';
  switch (body[0]) {
    case 'V': return alone ? Request::kVersion : Request::kUnknown;
    case 'I': return alone ? Request::kInfo : Request::kUnknown;
    case 'P': return alone ? Request::kPhoto : Request::kUnknown;
    case 'N': return alone ? Request::kNetwork : Request::kUnknown;
    case 'B': return alone ? Request::kUpdates : Request::kUnknown;
    case 'F': return alone ? Request::kInstall : Request::kUnknown;
    case 'R': return alone ? Request::kRobot : Request::kUnknown;
    case 'W': return alone ? Request::kUnknown : Request::kWifi;
    case 'K': return alone ? Request::kUnknown : Request::kKeys;
    default: return Request::kUnknown;
  }
}

namespace {

int hexDigit(char c) {
  if (c >= '0' && c <= '9') {
    return c - '0';
  }
  if (c >= 'a' && c <= 'f') {
    return c - 'a' + 10;
  }
  return -1;
}

// Finds the two fields after the letter. False if there aren't exactly two.
bool twoFields(const char* body, const char** first, size_t* firstLength, const char** second,
               size_t* secondLength) {
  if (strlen(body) < 3U || body[1] != ',') {
    return false;
  }
  *first = body + 2;
  const char* comma = strchr(*first, ',');
  if (comma == nullptr || strchr(comma + 1, ',') != nullptr) {
    return false;
  }
  *firstLength = static_cast<size_t>(comma - *first);
  *second = comma + 1;
  *secondLength = strlen(*second);
  return true;
}

// Text of up to size - 1 bytes. A zero byte inside would hide what follows it.
bool textFromHex(const char* hex, size_t hexLength, char* out, size_t size) {
  memset(out, 0, size);
  const size_t length = hexLength / 2U;
  return length < size && fromHex(hex, hexLength, reinterpret_cast<uint8_t*>(out), length) && strlen(out) == length;
}

}  // namespace

bool fromHex(const char* text, size_t textLength, uint8_t* out, size_t size) {
  if (textLength != 2U * size) {
    return false;
  }
  for (size_t i = 0; i < size; ++i) {
    const int high = hexDigit(text[2U * i]);
    const int low = hexDigit(text[2U * i + 1U]);
    if (high < 0 || low < 0) {
      return false;
    }
    out[i] = static_cast<uint8_t>(high * 16 + low);
  }
  return true;
}

void toHex(const uint8_t* data, size_t size, char* out) {
  const char digits[] = "0123456789abcdef";
  for (size_t i = 0; i < size; ++i) {
    out[2U * i] = digits[data[i] >> 4U];
    out[2U * i + 1U] = digits[data[i] & 0x0FU];
  }
  out[2U * size] = '\0';
}

bool parseWifi(const char* body, WifiSettings* out) {
  const char* ssid = nullptr;
  const char* password = nullptr;
  size_t ssidLength = 0U;
  size_t passwordLength = 0U;
  if (!twoFields(body, &ssid, &ssidLength, &password, &passwordLength) ||
      !textFromHex(ssid, ssidLength, out->ssid, sizeof out->ssid) ||
      !textFromHex(password, passwordLength, out->password, sizeof out->password)) {
    return false;
  }
  // Both empty: forget the network. An open network, without a password, is
  // refused (S11). WPA2 passwords have 8 characters or more.
  return ssidLength == 0U ? passwordLength == 0U : passwordLength >= 2U * 8U;
}

bool parseKeys(const char* body, Keys* out) {
  const char* link = nullptr;
  const char* updates = nullptr;
  size_t linkLength = 0U;
  size_t updatesLength = 0U;
  return twoFields(body, &link, &linkLength, &updates, &updatesLength) &&
         fromHex(link, linkLength, out->link, sizeof out->link) &&
         fromHex(updates, updatesLength, out->updates, sizeof out->updates) && out->updates[0] == 0x04U;
}

namespace {
bool fits(int written, size_t size) {
  return written > 0 && static_cast<size_t>(written) < size;
}
}  // namespace

bool formatInfo(const BoardInfo& info, char* out, size_t size) {
  return fits(snprintf(out, size,
                       "{I,%" PRIu32 ",%d,%" PRIu32 ",%" PRIu32 ",%" PRIu32 ",%d,%" PRIu32 "}\n",
                       info.uptimeMs, info.resetReason, info.flashBytes, info.psramBytes, info.sensorId,
                       info.cameraError, info.freeHeap),
              size);
}

bool formatPhotoHeader(uint32_t length, uint32_t crc32, char* out, size_t size) {
  return fits(snprintf(out, size, "{P,%" PRIu32 ",%08" PRIx32 "}\n", length, crc32), size);
}

}  // namespace oc
