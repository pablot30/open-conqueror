// The line sensors' pins and the calibration's place in EEPROM. Pins come
// from docs/hardware/pin-map.md, sides checked on our robot.
#include "line.h"

#include <avr/eeprom.h>
#include <avr/io.h>
#include <board.h>

namespace oc {
namespace line_hw {

namespace {

uint8_t* const kEepromStart = reinterpret_cast<uint8_t*>(0);

uint8_t pending[kLineRecordSize];
uint8_t written = kLineRecordSize;  // nothing to write

}  // namespace

LineReadings read() {
  LineReadings readings = {{0U, 0U, 0U}};
  for (uint8_t i = 0U; i < kLineSensorCount; ++i) {
    // Left, middle and right are on A2, A1 and A0.
    readings.raw[i] = board::readAdc(static_cast<uint8_t>((kLineSensorCount - 1U) - i));
  }
  return readings;
}

LineReadings readPulledUp() {
  const uint8_t pins = _BV(PORTC0) | _BV(PORTC1) | _BV(PORTC2);  // A0 to A2
  PORTC |= pins;
  const LineReadings readings = read();
  PORTC &= static_cast<uint8_t>(~pins);
  return readings;
}

bool load(LineCalibration& calibration) {
  uint8_t record[kLineRecordSize];
  for (uint8_t i = 0U; i < kLineRecordSize; ++i) {
    record[i] = eeprom_read_byte(kEepromStart + i);
  }
  return decodeLineCalibration(record, calibration);
}

void store(const LineCalibration& calibration) {
  encodeLineCalibration(calibration, pending);
  written = 0U;
}

void update() {
  if ((written < kLineRecordSize) && eeprom_is_ready()) {
    eeprom_update_byte(kEepromStart + written, pending[written]);  // starts the write and returns
    ++written;
  }
}

}  // namespace line_hw
}  // namespace oc
