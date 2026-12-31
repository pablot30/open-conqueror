// Trigger and echo timing for the ultrasonic module (D13 trigger, D12 echo).
// The echo's rising and falling edges come from the shared pin-change
// interrupt in hal/pinchange, with micros() timestamps (4 microsecond steps
// at 16 MHz, about 0.7 mm). Nothing here waits for the echo.
#include <Arduino.h>

#include <pinchange.h>

#include "ultrasonic.h"

namespace oc {
namespace ultrasonic_hw {

namespace {

const uint8_t kTrigger = _BV(PORTB5);  // D13
const uint8_t kEchoPin = 12U;
// The module wants a trigger pulse of at least 10 microseconds. This is the
// only wait in the unit, and it is 10 microseconds.
const uint16_t kTriggerPulseUs = 10U;

volatile uint32_t riseUs = 0U;
volatile uint32_t widthUs_ = 0U;
volatile bool risen = false;
volatile bool complete = false;

// Runs in the interrupt.
void onEdge(bool high, uint32_t atUs) {
  if (high) {
    riseUs = atUs;
    risen = true;
  } else if (risen) {
    widthUs_ = atUs - riseUs;
    risen = false;
    complete = true;
  } else {
    // A falling edge with no rising one: a trigger glitch. Ignore it.
  }
}

}  // namespace

void begin() {
  PORTB &= static_cast<uint8_t>(~kTrigger);
  DDRB |= kTrigger;
  DDRB &= static_cast<uint8_t>(~_BV(DDB4));  // D12 is PB4, an input
  pinchange::attach(kEchoPin, onEdge);
}

void trigger() {
  noInterrupts();
  risen = false;
  complete = false;
  interrupts();
  PORTB |= kTrigger;
  delayMicroseconds(kTriggerPulseUs);
  PORTB &= static_cast<uint8_t>(~kTrigger);
}

bool takeEcho(uint32_t& widthUs) {
  noInterrupts();
  const bool done = complete;
  widthUs = widthUs_;
  complete = false;
  interrupts();
  return done;
}

}  // namespace ultrasonic_hw
}  // namespace oc
