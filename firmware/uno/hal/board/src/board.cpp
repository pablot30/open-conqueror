#include "board.h"

#include <avr/io.h>

namespace oc {
namespace board {

namespace {

// Pin to port bit: the UNO's pin mapping, and the ATmega328P datasheet for
// what the ports and Timer0 do.
const uint8_t kModeButton = _BV(PIND2);  // D2: pulled up, low when pressed
const uint8_t kStandby = _BV(PORTD3);    // D3: TB6612 STBY, both motors
const uint8_t kPwmRight = _BV(PORTD5);   // D5: channel A, Timer0's output B
const uint8_t kPwmLeft = _BV(PORTD6);    // D6: channel B, Timer0's output A
const uint8_t kDirRight = _BV(PORTD7);   // D7: AIN1; AIN2 is its inverse
const uint8_t kDirLeft = _BV(PORTB0);    // D8: BIN1; BIN2 is its inverse
const uint8_t kBatteryChannel = 3U;      // A3

// The size of a PWM value, at most 255.
uint8_t magnitudeOf(int16_t pwm) {
  const int16_t magnitude = (pwm < 0) ? static_cast<int16_t>(-pwm) : pwm;
  return (magnitude > 255) ? static_cast<uint8_t>(255U) : static_cast<uint8_t>(magnitude);
}

}  // namespace

void init() {
  PORTD &= static_cast<uint8_t>(~kStandby);
  DDRD |= kStandby;
  TCCR0A &= static_cast<uint8_t>(~(_BV(COM0B1) | _BV(COM0A1)));  // no PWM, also if init() runs again
  PORTD &= static_cast<uint8_t>(~(kPwmRight | kPwmLeft));
  DDRD |= static_cast<uint8_t>(kPwmRight | kPwmLeft | kDirRight);
  DDRB |= kDirLeft;
  DDRD &= static_cast<uint8_t>(~kModeButton);  // the shield has its own pull-up
}

// Direction pin high drives the track forward. Source: the stock firmware,
// confirmed on our robot in docs/notebook/2026-11-06-motor-channels.md.
void setMotors(bool enabled, int16_t left, int16_t right) {
  if (!enabled) {
    PORTD &= static_cast<uint8_t>(~kStandby);
  }
  // PWM 0 is a short brake on the TB6612. Timer0 can't give a steady low: its
  // shortest pulse is one step. So for 0 the pin leaves the timer, and is set
  // low as a plain output. 255 is a steady high from the timer.
  const uint8_t rightPwm = magnitudeOf(right);
  if (right >= 0) {
    PORTD |= kDirRight;
  } else {
    PORTD &= static_cast<uint8_t>(~kDirRight);
  }
  OCR0B = rightPwm;
  if (rightPwm != 0U) {
    TCCR0A |= _BV(COM0B1);
  } else {
    TCCR0A &= static_cast<uint8_t>(~_BV(COM0B1));
    PORTD &= static_cast<uint8_t>(~kPwmRight);
  }
  const uint8_t leftPwm = magnitudeOf(left);
  if (left >= 0) {
    PORTB |= kDirLeft;
  } else {
    PORTB &= static_cast<uint8_t>(~kDirLeft);
  }
  OCR0A = leftPwm;
  if (leftPwm != 0U) {
    TCCR0A |= _BV(COM0A1);
  } else {
    TCCR0A &= static_cast<uint8_t>(~_BV(COM0A1));
    PORTD &= static_cast<uint8_t>(~kPwmLeft);
  }
  if (enabled) {
    PORTD |= kStandby;
  }
}

uint16_t readBatteryAdc() { return readAdc(kBatteryChannel); }

bool modeButtonPressed() { return (PIND & kModeButton) == 0U; }

}  // namespace board
}  // namespace oc
