// The analog converter. Channels 0 to 5 are A0 to A5 (ATmega328P datasheet,
// "Analog-to-Digital Converter").
#include <avr/io.h>

#include "board.h"

namespace oc {
namespace board {

uint16_t readAdc(uint8_t channel) {
  ADMUX = static_cast<uint8_t>(_BV(REFS0) | channel);  // against the 5 V supply
  ADCSRA |= _BV(ADSC);
  while ((ADCSRA & _BV(ADSC)) != 0U) {
    // about 0.1 ms
  }
  return ADC;
}

}  // namespace board
}  // namespace oc
