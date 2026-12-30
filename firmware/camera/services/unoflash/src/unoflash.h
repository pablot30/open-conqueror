// Writes new firmware to the UNO through its factory bootloader, in an order that
// keeps a half-written firmware from running. No hardware in it.
#pragma once

#include <stddef.h>
#include <stdint.h>

namespace oc {

// The serial line to the UNO, and time. The board's version drives a UART; the
// tests' versions drive a simulated UNO.
class UnoPort {
 public:
  virtual ~UnoPort() = default;
  virtual void setBaud(uint32_t baud) = 0;
  virtual void write(const uint8_t* data, size_t length) = 0;
  // Returns how many bytes arrived within the time given.
  virtual size_t read(uint8_t* data, size_t length, uint32_t timeoutMs) = 0;
  virtual void sleepMs(uint32_t ms) = 0;
};

enum class FlashResult : uint8_t {
  kDone,        // every page was written and read back
  kBadImage,    // nothing was written: too long, or not a UNO firmware
  kRefused,     // nothing was written: the UNO refused, for example while driving
  kNoAnswer,    // nothing was written: the UNO doesn't answer
  kWrongChip,   // nothing was written: not the chip or the bootloader we know
  kIncomplete,  // writing began and didn't finish: call again with the same image.
                // If that keeps failing, a person must flash the UNO over USB
};

// The bootloader starts here, and updateUno() never writes from here on.
constexpr size_t kUnoFlashLimit = 0x7E00;

// Blocks for several seconds, so it needs its own task. Calling it again after any
// interruption, a power cut included, picks the update up from wherever it stopped.
FlashResult updateUno(UnoPort& port, const uint8_t* image, size_t length);

}  // namespace oc
