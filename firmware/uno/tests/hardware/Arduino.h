// A stand-in for the parts of the Arduino core that uno.ino and hal/board use.
// robot.cpp implements them on the simulated robot.
#ifndef OC_TESTS_ARDUINO_H
#define OC_TESTS_ARDUINO_H

#include <stddef.h>
#include <stdint.h>

#if defined(_MSC_VER)
#define __attribute__(x)  // GCC's, which the UNO's compiler knows and this one doesn't
#endif

const uint8_t LOW = 0U;
const uint8_t HIGH = 1U;
const uint8_t INPUT = 0U;
const uint8_t OUTPUT = 1U;
const uint8_t A3 = 17U;

void pinMode(uint8_t pin, uint8_t mode);
void digitalWrite(uint8_t pin, uint8_t level);
int digitalRead(uint8_t pin);
void analogWrite(uint8_t pin, int value);
int analogRead(uint8_t pin);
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
