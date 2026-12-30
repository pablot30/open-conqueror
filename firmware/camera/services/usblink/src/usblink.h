// The messages between the computer and the camera board: text in braces, over
// USB and over the network.
#ifndef OC_USBLINK_H
#define OC_USBLINK_H

#include <stddef.h>
#include <stdint.h>

namespace oc {

// Finds {...} messages in the incoming bytes and ignores everything else.
class MessageReader {
 public:
  // True when a message is complete. Then body() is the text between the braces,
  // or empty if it was too long.
  bool push(uint8_t byte);
  const char* body() const { return body_; }
  // Forgets the last message, which may hold a password.
  void clear();

 private:
  static const size_t kMaxBody = 220U;
  char body_[kMaxBody + 1U] = {};
  size_t length_ = 0U;
  bool inside_ = false;
  bool tooLong_ = false;
};

enum class Request : uint8_t { kVersion, kInfo, kPhoto, kNetwork, kUpdates, kInstall, kRobot, kWifi, kKeys, kUnknown };

// What a message asks for. Only looks at its first field.
Request requestIn(const char* body);

struct WifiSettings {
  char ssid[33];      // empty: stay off Wi-Fi
  char password[65];
};
const size_t kLinkKeySize = 32U;
const size_t kPublicKeySize = 65U;  // an uncompressed P-256 point
struct Keys {
  uint8_t link[kLinkKeySize];       // shared with the paired computer
  uint8_t updates[kPublicKeySize];  // checks the signature of updates
};

// W,ssid,password and K,link,updates, each field in hexadecimal. False if
// anything is wrong; then the output isn't to be used.
bool parseWifi(const char* body, WifiSettings* out);
bool parseKeys(const char* body, Keys* out);

// Hexadecimal. fromHex() needs exactly `size` bytes; toHex() writes 2 * size
// characters and a zero.
bool fromHex(const char* text, size_t textLength, uint8_t* out, size_t size);
void toHex(const uint8_t* data, size_t size, char* out);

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
