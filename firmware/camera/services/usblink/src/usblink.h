// The messages between the computer and the camera board over USB.
#ifndef OC_USBLINK_H
#define OC_USBLINK_H

#include <stddef.h>
#include <stdint.h>

namespace oc {

enum class Request : uint8_t { kNone, kVersion, kInfo, kPhoto, kUnknown };

// Finds {...} requests in the incoming bytes and ignores everything else.
class RequestReader {
 public:
  // Returns kNone until a request is complete.
  Request push(uint8_t byte);

 private:
  static const size_t kMaxBody = 8U;
  char body_[kMaxBody] = {};
  size_t length_ = 0U;
  bool inside_ = false;
  bool tooLong_ = false;
};

struct BoardInfo {
  uint32_t uptimeMs;
  int resetReason;      // ESP-IDF's esp_reset_reason_t
  uint32_t flashBytes;
  uint32_t psramBytes;  // 0: not found
  uint32_t sensorId;    // the image sensor's product ID, 0: no camera
  int cameraError;      // ESP-IDF's esp_err_t, 0: the camera started
  uint32_t freeHeap;    // the lowest since the start
};

// Both write one line, and return false if it doesn't fit.
bool formatInfo(const BoardInfo& info, char* out, size_t size);
// The JPEG's bytes follow the header. A length of 0 means there's no photo.
bool formatPhotoHeader(uint32_t length, uint32_t crc32, char* out, size_t size);

}  // namespace oc

#endif
