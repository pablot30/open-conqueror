#include "line.h"

namespace oc {

namespace {

const uint8_t kRecordVersion = 1U;
const uint16_t kAdcMax = 1023U;

uint8_t crc8(const uint8_t* data, uint8_t length) {  // polynomial 0x07
  uint8_t crc = 0xFFU;  // not 0, so a record of zeros fails
  for (uint8_t i = 0U; i < length; ++i) {
    crc ^= data[i];
    for (uint8_t bit = 0U; bit < 8U; ++bit) {
      const bool high = (crc & 0x80U) != 0U;
      crc = static_cast<uint8_t>(crc << 1U);
      if (high) {
        crc ^= 0x07U;
      }
    }
  }
  return crc;
}

uint8_t darkness(uint16_t raw, uint16_t floor, uint16_t line) {
  if (raw <= floor) {
    return 0U;
  }
  if (raw >= line) {
    return 100U;
  }
  const uint32_t percent = (static_cast<uint32_t>(raw - floor) * 100U) / static_cast<uint32_t>(line - floor);
  return (percent < config::kLineIgnorePercent) ? static_cast<uint8_t>(0U) : static_cast<uint8_t>(percent);
}

}  // namespace

bool lineCalibrationValid(const LineCalibration& calibration) {
  for (uint8_t i = 0U; i < kLineSensorCount; ++i) {
    if ((calibration.line[i] > kAdcMax) || (calibration.floor[i] > calibration.line[i]) ||
        ((calibration.line[i] - calibration.floor[i]) < config::kLineMinContrast)) {
      return false;
    }
  }
  return true;
}

void LineSweep::reset() {
  for (uint8_t i = 0U; i < kLineSensorCount; ++i) {
    calibration_.floor[i] = kAdcMax;
    calibration_.line[i] = 0U;
  }
}

void LineSweep::add(const LineReadings& readings) {
  for (uint8_t i = 0U; i < kLineSensorCount; ++i) {
    if (readings.raw[i] < calibration_.floor[i]) {
      calibration_.floor[i] = readings.raw[i];
    }
    if (readings.raw[i] > calibration_.line[i]) {
      calibration_.line[i] = readings.raw[i];
    }
  }
}

LinePosition locateLine(const LineReadings& readings, const LineCalibration& calibration) {
  LinePosition position;
  position.seen = LineSeen::kNone;
  position.tenthMm = 0;
  int16_t sum = 0;
  bool allDark = true;
  for (uint8_t i = 0U; i < kLineSensorCount; ++i) {
    position.dark[i] = darkness(readings.raw[i], calibration.floor[i], calibration.line[i]);
    sum = static_cast<int16_t>(sum + position.dark[i]);
    allDark = allDark && (position.dark[i] >= config::kLineAllDarkPercent);
  }
  if (allDark) {
    position.seen = LineSeen::kAllDark;
  } else if (sum >= static_cast<int16_t>(config::kLineSeenPercent)) {
    // The average of the sensors' places, weighted by how dark each one is.
    const int32_t difference = static_cast<int32_t>(position.dark[0]) - static_cast<int32_t>(position.dark[2]);
    position.seen = LineSeen::kLine;
    position.tenthMm = static_cast<int16_t>((difference * config::kLineSpacingTenthMm) / sum);
  } else {
    // only floor
  }
  return position;
}

bool FloorWatch::update(const LineReadings& readings, const LineCalibration& calibration) {
  for (uint8_t i = 0U; i < kLineSensorCount; ++i) {
    uint16_t limit = static_cast<uint16_t>(
        calibration.line[i] - (static_cast<uint16_t>(calibration.line[i] - calibration.floor[i]) / 10U));
    if (limit < config::kFloorLostMinRaw) {
      limit = config::kFloorLostMinRaw;
    } else if (limit > config::kFloorLostMaxRaw) {
      limit = config::kFloorLostMaxRaw;
    } else {
      // within the limits
    }
    if (readings.raw[i] < limit) {
      darkFrames_ = 0U;  // one sensor sees floor
      return false;
    }
  }
  if (darkFrames_ < config::kFloorLostFrames) {
    ++darkFrames_;
  }
  return darkFrames_ >= config::kFloorLostFrames;
}

void encodeLineCalibration(const LineCalibration& calibration, uint8_t record[kLineRecordSize]) {
  uint8_t at = 0U;
  record[at] = kRecordVersion;
  ++at;
  for (uint8_t i = 0U; i < kLineSensorCount; ++i) {
    const uint16_t values[2] = {calibration.floor[i], calibration.line[i]};
    for (uint16_t value : values) {
      record[at] = static_cast<uint8_t>(value & 0xFFU);
      record[at + 1U] = static_cast<uint8_t>(value >> 8U);
      at = static_cast<uint8_t>(at + 2U);
    }
  }
  record[at] = crc8(record, at);
}

bool decodeLineCalibration(const uint8_t record[kLineRecordSize], LineCalibration& calibration) {
  if ((record[0] != kRecordVersion) || (crc8(record, kLineRecordSize - 1U) != record[kLineRecordSize - 1U])) {
    return false;
  }
  LineCalibration read;
  uint8_t at = 1U;
  for (uint8_t i = 0U; i < kLineSensorCount; ++i) {
    read.floor[i] = static_cast<uint16_t>(record[at] | (static_cast<uint16_t>(record[at + 1U]) << 8U));
    read.line[i] = static_cast<uint16_t>(record[at + 2U] | (static_cast<uint16_t>(record[at + 3U]) << 8U));
    at = static_cast<uint8_t>(at + 4U);
  }
  if (!lineCalibrationValid(read)) {
    return false;
  }
  calibration = read;
  return true;
}

}  // namespace oc
