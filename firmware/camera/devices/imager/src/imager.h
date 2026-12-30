// Takes photos with the camera board's image sensor.
#ifndef OC_IMAGER_H
#define OC_IMAGER_H

#include <stddef.h>
#include <stdint.h>

#include <atomic>

namespace oc {

struct Photo {
  const uint8_t* data;  // a JPEG, or null if there's no photo
  size_t length;
};

class Imager {
 public:
  static const int kStarting = -1;

  // Starts the sensor and lets its exposure settle. Without a sensor it can
  // take 20 s to give up, so it may run in its own task: error() says when it's
  // done, and take() gives no photo until then.
  void begin();
  // The photo stays valid until release(). Call release() after every take().
  Photo take();
  void release();

  uint32_t sensorId() const { return sensorId_; }  // 0: no sensor found
  int error() const { return error_; }             // ESP-IDF's esp_err_t, 0: started, or kStarting

 private:
  void* frame_ = nullptr;
  uint32_t sensorId_ = 0U;
  std::atomic<int> error_{kStarting};
};

}  // namespace oc

#endif
