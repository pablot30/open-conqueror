// A stand-in for the ATmega328P registers that hal/board uses. Here they're
// plain variables: robot.cpp reads the motors' pins from them and sets the
// button's.
#ifndef OC_TESTS_IO_H
#define OC_TESTS_IO_H

#include <stdint.h>

#define _BV(bit) (1U << (bit))

extern uint8_t PORTB;
extern uint8_t DDRB;
extern uint8_t PORTD;
extern uint8_t DDRD;
extern uint8_t PIND;
extern uint8_t TCCR0A;
extern uint8_t OCR0A;
extern uint8_t OCR0B;

const uint8_t PORTB0 = 0U;
const uint8_t PIND2 = 2U;
const uint8_t PORTD3 = 3U;
const uint8_t PORTD5 = 5U;
const uint8_t PORTD6 = 6U;
const uint8_t PORTD7 = 7U;
const uint8_t COM0B1 = 5U;
const uint8_t COM0A1 = 7U;

#endif  // OC_TESTS_IO_H
