// Pan on D10 and tilt on D11 (docs/hardware/pin-map.md). Our own driver for
// these two servos, in place of the Arduino Servo library, which serves up to
// twelve on any pins (#148). It takes Timer1, which the rest of the firmware
// leaves free. Registers are from the ATmega328P datasheet, "16-bit
// Timer/Counter1 with PWM".
//
// A servo reads its angle from the width of a pulse that repeats every 20 ms.
// The compare interrupt runs three times a period: it starts the pan pulse,
// ends it and starts the tilt pulse, then ends that and waits for the rest.
// Other work, such as sending the LED's colour, can hold the interrupt back by
// up to 30 us. So a pulse is timed from when it really started, which keeps
// its width right, and the period from when it was planned.
#include <avr/interrupt.h>
#include <avr/io.h>

#include "servos.h"

namespace oc {
namespace servos_hw {

namespace {

const uint8_t kPan = _BV(2);   // PB2, D10
const uint8_t kTilt = _BV(3);  // PB3, D11

// Timer1 counts in steps of 0.5 us.
const uint16_t kPeriodTicks = 40000U;    // 20 ms
const uint16_t kStartDelayTicks = 100U;  // 50 us, so the first compare is still ahead
// From the compare to the pin changing: the interrupt's own time, taken off
// each pulse. Measured in a simulator.
const uint16_t kLatencyTicks = 6U;

enum class Phase : uint8_t { kPanStarts, kTiltStarts, kTiltEnds };

volatile uint16_t panTicks = 0U;
volatile uint16_t tiltTicks = 0U;
volatile bool wanted = false;
Phase phase = Phase::kPanStarts;  // only the interrupt uses it while it's on
uint16_t periodStart = 0U;        // when this period was planned to start

// The Servo library's range, so angles mean what they did: 544 us at 0
// degrees to 2400 us at 180, which is 1088 to 4800 ticks. 165 / 8 is 20.625
// ticks a degree, and the exact figure is 20.622.
uint16_t ticksFor(uint8_t degrees) {
  const uint8_t limited = (degrees > 180U) ? static_cast<uint8_t>(180U) : degrees;
  return static_cast<uint16_t>(1088U + ((limited * 165U) / 8U));
}

// Plans the end of the pulse that has just started.
void endAfter(uint16_t ticks) { OCR1A = static_cast<uint16_t>((TCNT1 + ticks) - kLatencyTicks); }

// Runs in the interrupt.
void onCompare() {
  switch (phase) {
    case Phase::kPanStarts:
      if (!wanted) {
        TIMSK1 = 0U;  // released: no more interrupts, and both pins stay low
        return;
      }
      periodStart = OCR1A;
      PORTB = static_cast<uint8_t>(PORTB | kPan);
      endAfter(panTicks);
      phase = Phase::kTiltStarts;
      break;
    case Phase::kTiltStarts:
      PORTB = static_cast<uint8_t>((PORTB & ~kPan) | kTilt);
      endAfter(tiltTicks);
      phase = Phase::kTiltEnds;
      break;
    case Phase::kTiltEnds:
    default:
      PORTB = static_cast<uint8_t>(PORTB & ~kTilt);
      OCR1A = static_cast<uint16_t>(periodStart + kPeriodTicks);
      phase = Phase::kPanStarts;
      break;
  }
}

}  // namespace

void move(uint8_t panDeg, uint8_t tiltDeg) {
  const uint16_t newPan = ticksFor(panDeg);
  const uint16_t newTilt = ticksFor(tiltDeg);
  const uint8_t saved = SREG;
  cli();
  panTicks = newPan;
  tiltTicks = newTilt;
  wanted = true;
  if ((TIMSK1 & _BV(OCIE1A)) == 0U) {
    DDRB = static_cast<uint8_t>(DDRB | kPan | kTilt);
    TCCR1A = 0U;         // count up freely; the pins are ours to set
    TCCR1B = _BV(CS11);  // 16 MHz / 8
    phase = Phase::kPanStarts;
    OCR1A = static_cast<uint16_t>(TCNT1 + kStartDelayTicks);
    TIFR1 = _BV(OCF1A);  // forget an old compare
    TIMSK1 = _BV(OCIE1A);
  }
  SREG = saved;
}

// The interrupt finishes the pulses it has started, then turns itself off.
void release() { wanted = false; }

}  // namespace servos_hw
}  // namespace oc

ISR(TIMER1_COMPA_vect) { oc::servos_hw::onCompare(); }
