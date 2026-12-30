#include "usblink.h"

#include <inttypes.h>
#include <stdio.h>

namespace oc {

Request RequestReader::push(uint8_t byte) {
  const char c = static_cast<char>(byte);
  if (c == '{') {
    inside_ = true;
    tooLong_ = false;
    length_ = 0U;
    return Request::kNone;
  }
  if (!inside_) {
    return Request::kNone;
  }
  if (c != '}') {
    if (length_ < kMaxBody) {
      body_[length_++] = c;
    } else {
      tooLong_ = true;
    }
    return Request::kNone;
  }
  inside_ = false;
  if (tooLong_ || length_ != 1U) {
    return Request::kUnknown;
  }
  switch (body_[0]) {
    case 'V': return Request::kVersion;
    case 'I': return Request::kInfo;
    case 'P': return Request::kPhoto;
    default: return Request::kUnknown;
  }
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
