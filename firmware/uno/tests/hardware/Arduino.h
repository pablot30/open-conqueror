// A stand-in for the parts of the Arduino core that uno.ino uses.
// robot.cpp implements them on the simulated robot.
#ifndef OC_TESTS_ARDUINO_H
#define OC_TESTS_ARDUINO_H

#include <stddef.h>
#include <stdint.h>

#if defined(_MSC_VER)
#define __attribute__(x)  // GCC's, which the UNO's compiler knows and this one doesn't
#endif

uint32_t millis();
uint32_t micros();

class SimulatedSerial {
 public:
  void begin(uint32_t baud);
  int available();
  int read();
  int availableForWrite();
  size_t write(const char* data, size_t length);
  size_t write(char c);
  void flush();
};
extern SimulatedSerial Serial;

#endif  // OC_TESTS_ARDUINO_H
