// The serial line to the UNO: 9600 baud, on the 4-pin cable
// (docs/hardware/camera-board.md).
#ifndef OC_UNOLINE_H
#define OC_UNOLINE_H

#include <stddef.h>
#include <stdint.h>

namespace oc {
namespace unoline {

bool begin();
// All or nothing. False if too much is waiting already: at 9600 baud, 48 bytes
// take 50 ms.
bool write(const char* text, size_t length);
// Brakes both tracks, with {S}, whatever is waiting. Only one task may write.
void stopRobot();
// What has arrived so far. Doesn't wait.
size_t read(uint8_t* out, size_t size);

}  // namespace unoline
}  // namespace oc

#endif
