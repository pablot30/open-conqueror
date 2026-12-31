// The three line sensors: reads them, gives each its own calibration (T5),
// and works out where a dark line is under the robot (F6). line.cpp is the
// logic, with the floor check for S8; line_hw.cpp reads the pins and stores the calibration in EEPROM.
//
// Higher readings mean less light reflected, so a dark line reads high
// (docs/notebook/2026-11-06-first-sensor-readings.md, measured on our robot).
#ifndef OC_LINE_H
#define OC_LINE_H

#include <stdint.h>

namespace oc {

// Sensors in this order everywhere, the robot's own left first.
const uint8_t kLineSensorCount = 3U;

namespace config {
// Between neighbouring sensors, in tenths of a millimetre. Measured on our
// robot by the maintainer, 2026-12-29: about 13 mm, 3 cm across all three.
const int16_t kLineSpacingTenthMm = 130;
// A sensor's line must read at least this much above its floor. Proposed.
const uint16_t kLineMinContrast = 150U;
// Darkness, in percent between a sensor's floor and its line. Proposed.
const uint8_t kLineIgnorePercent = 10U;    // below this a sensor sees floor
const uint8_t kLineSeenPercent = 30U;      // the three together: a line is there
const uint8_t kLineAllDarkPercent = 70U;   // each of the three: no floor, or a crossing
// The floor check (S8). Lifted 30 cm, our sensors read about 1017, lifted 2 to
// 4 cm over a light table as little as 688, and the kit's line 772 to 826
// (measured). A sensor counts as seeing nothing from three quarters of its way
// from floor to line, but never below or above these, so a faint or a very
// dark line in the calibration can't move the limit too far.
const uint16_t kFloorLostMinRaw = 650U;
const uint16_t kFloorLostMaxRaw = 900U;
const uint8_t kFloorLostFrames = 3U;       // this long all three: 0.03 s (proposed)
}  // namespace config

struct LineReadings {
  uint16_t raw[kLineSensorCount];
};

struct LineCalibration {
  uint16_t floor[kLineSensorCount];
  uint16_t line[kLineSensorCount];
};

// True if every sensor saw enough contrast between floor and line.
bool lineCalibrationValid(const LineCalibration& calibration);

// Collects each sensor's lowest and highest reading during a sweep.
class LineSweep {
 public:
  LineSweep() { reset(); }
  void reset();
  void add(const LineReadings& readings);
  const LineCalibration& calibration() const { return calibration_; }

 private:
  LineCalibration calibration_;
};

enum class LineSeen : uint8_t {
  kNone,     // only floor
  kLine,
  kAllDark,  // all three dark: lifted, past a table's edge, or on a crossing
};

struct LinePosition {
  LineSeen seen;
  int16_t tenthMm;  // of the line from the robot's middle, positive left. Only for kLine
  uint8_t dark[kLineSensorCount];  // percent
};

LinePosition locateLine(const LineReadings& readings, const LineCalibration& calibration);

// Tells when there's no floor under the sensors (S8). Works without a stored
// calibration too: one of zeros gives the lowest limit. A line right across
// all three sensors reads the same, so it counts as no floor.
class FloorWatch {
 public:
  // Call every frame. Returns true while the floor is gone.
  bool update(const LineReadings& readings, const LineCalibration& calibration);

 private:
  uint8_t darkFrames_ = 0U;
};

// The calibration as stored: a layout version, the six values and a CRC, so
// a half-written or never-written record is rejected.
const uint8_t kLineRecordSize = 14U;
void encodeLineCalibration(const LineCalibration& calibration, uint8_t record[kLineRecordSize]);
// Returns false, and leaves calibration alone, if the record isn't good.
bool decodeLineCalibration(const uint8_t record[kLineRecordSize], LineCalibration& calibration);

namespace line_hw {
// Three ADC readings, about 0.35 ms together.
LineReadings read();
// The same with the UNO's own pull-ups on, for the self-check (F20): an input
// with nothing connected then reads close to 1023 instead of floating.
LineReadings readPulledUp();
bool load(LineCalibration& calibration);
// Starts storing a calibration. One EEPROM byte takes 3.4 ms, so update()
// writes at most one a frame and never waits (T2).
void store(const LineCalibration& calibration);
void update();
}  // namespace line_hw

}  // namespace oc

#endif  // OC_LINE_H
