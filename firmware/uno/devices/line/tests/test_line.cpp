#include "check.h"
#include "line.h"

using oc::LineCalibration;
using oc::LinePosition;
using oc::LineReadings;
using oc::LineSeen;
using oc::LineSweep;

namespace {

// White paper and a dark line, with the right sensor about 100 counts low,
// as on our robot. The line's values are a guess until measured.
const LineCalibration kPaper = {{210U, 210U, 90U}, {800U, 800U, 690U}};

void eachSensorHasItsOwnCalibration() {  // T5
  LineSweep sweep;
  sweep.add({{210U, 800U, 90U}});
  sweep.add({{800U, 210U, 690U}});
  sweep.add({{500U, 500U, 400U}});
  const LineCalibration& c = sweep.calibration();
  for (uint8_t i = 0U; i < oc::kLineSensorCount; ++i) {
    CHECK(c.floor[i] == kPaper.floor[i] && c.line[i] == kPaper.line[i]);
  }
  CHECK(oc::lineCalibrationValid(c));
  sweep.reset();
  CHECK(!oc::lineCalibrationValid(sweep.calibration()));  // nothing seen yet
}

void aSensorWithoutContrastIsRefused() {  // F6
  LineCalibration c = kPaper;
  c.line[2] = static_cast<uint16_t>(c.floor[2] + oc::config::kLineMinContrast - 1U);
  CHECK(!oc::lineCalibrationValid(c));
  c.line[2] = static_cast<uint16_t>(c.floor[2] + oc::config::kLineMinContrast);
  CHECK(oc::lineCalibrationValid(c));
}

void saysWhereTheLineIs() {  // F6: positive is the robot's left
  LinePosition p = oc::locateLine({{210U, 800U, 90U}}, kPaper);
  CHECK(p.seen == LineSeen::kLine && p.tenthMm == 0);
  p = oc::locateLine({{800U, 210U, 90U}}, kPaper);
  CHECK(p.seen == LineSeen::kLine && p.tenthMm == oc::config::kLineSpacingTenthMm);
  p = oc::locateLine({{210U, 210U, 690U}}, kPaper);
  CHECK(p.seen == LineSeen::kLine && p.tenthMm == -oc::config::kLineSpacingTenthMm);
  p = oc::locateLine({{800U, 800U, 90U}}, kPaper);
  CHECK(p.tenthMm == oc::config::kLineSpacingTenthMm / 2);
}

void theLowSensorDoesNotPullToOneSide() {  // T5: half dark on both sides is centred
  const LinePosition p = oc::locateLine({{505U, 800U, 390U}}, kPaper);
  CHECK(p.dark[0] == 50U && p.dark[2] == 50U && p.tenthMm == 0);
}

void tellsFloorFromLineFromAllDark() {
  CHECK(oc::locateLine({{210U, 210U, 90U}}, kPaper).seen == LineSeen::kNone);
  CHECK(oc::locateLine({{250U, 250U, 130U}}, kPaper).seen == LineSeen::kNone);  // a crease's shadow
  CHECK(oc::locateLine({{800U, 800U, 690U}}, kPaper).seen == LineSeen::kAllDark);
  CHECK(oc::locateLine({{970U, 970U, 960U}}, kPaper).seen == LineSeen::kAllDark);  // lifted
}

void theStoredRecordComesBack() {  // T5
  uint8_t record[oc::kLineRecordSize];
  oc::encodeLineCalibration(kPaper, record);
  LineCalibration back = {{0U, 0U, 0U}, {0U, 0U, 0U}};
  CHECK(oc::decodeLineCalibration(record, back));
  for (uint8_t i = 0U; i < oc::kLineSensorCount; ++i) {
    CHECK(back.floor[i] == kPaper.floor[i] && back.line[i] == kPaper.line[i]);
  }
}

void aBadRecordIsRejected() {  // T5: power lost while writing, or never written
  uint8_t record[oc::kLineRecordSize];
  LineCalibration untouched = kPaper;
  for (uint8_t i = 0U; i < oc::kLineRecordSize; ++i) {
    oc::encodeLineCalibration(kPaper, record);
    record[i] ^= 0x10U;
    CHECK(!oc::decodeLineCalibration(record, untouched));
  }
  const uint8_t fills[] = {0xFFU, 0x00U};
  for (uint8_t fill : fills) {
    for (uint8_t i = 0U; i < oc::kLineRecordSize; ++i) {
      record[i] = fill;
    }
    CHECK(!oc::decodeLineCalibration(record, untouched));
  }
  CHECK(untouched.floor[0] == kPaper.floor[0] && untouched.line[2] == kPaper.line[2]);
}

bool goneAfter(oc::FloorWatch& watch, uint16_t left, uint16_t middle, uint16_t right, int frames,
               const LineCalibration& calibration) {
  bool gone = false;
  for (int i = 0; i < frames; ++i) {
    gone = watch.update({{left, middle, right}}, calibration);
  }
  return gone;
}

void noFloorTakesAllThreeSensorsForAMoment() {  // S8
  const LineCalibration mat = {{45U, 44U, 41U}, {803U, 805U, 773U}};  // stored on our robot, 2026-12-29
  oc::FloorWatch watch;
  CHECK(!goneAfter(watch, 960U, 970U, 956U, 2, mat));   // 0.02 s
  CHECK(goneAfter(watch, 960U, 970U, 956U, 1, mat));    // 0.03 s
  CHECK(!goneAfter(watch, 960U, 970U, 470U, 1, mat));   // one sees floor again: at once
  CHECK(!goneAfter(watch, 960U, 970U, 956U, 2, mat));   // and the count starts over
  CHECK(!goneAfter(watch, 960U, 970U, 470U, 200, mat)); // over the edge with one side only
  CHECK(!goneAfter(watch, 470U, 470U, 370U, 200, mat)); // our table, much darker than the mat
  CHECK(goneAfter(watch, 803U, 805U, 773U, 3, mat));    // a wide black line stops it too
}

void noFloorSeesASmallLift() {  // S8
  // Read on our robot on 2026-12-31, 2 to 4 cm above a light table. The first
  // two were below the old limits, about 752, which come from a line near 830.
  const LineCalibration mat = {{45U, 44U, 41U}, {831U, 831U, 782U}};
  oc::FloorWatch watch;
  CHECK(goneAfter(watch, 706U, 688U, 771U, 3, mat));
}

void noFloorWorksWithOddCalibrations() {  // S8, T5
  const LineCalibration none = {{0U, 0U, 0U}, {0U, 0U, 0U}};
  const LineCalibration faint = {{150U, 150U, 150U}, {400U, 400U, 400U}};
  const LineCalibration dark = {{500U, 500U, 500U}, {1020U, 1020U, 1020U}};
  const LineCalibration all[] = {none, faint, dark};
  for (const LineCalibration& calibration : all) {
    oc::FloorWatch watch;
    CHECK(!goneAfter(watch, 600U, 600U, 600U, 50, calibration));
    CHECK(goneAfter(watch, 956U, 956U, 956U, 3, calibration));
  }
}

}  // namespace

void runUnitTests() {
  noFloorTakesAllThreeSensorsForAMoment();
  noFloorSeesASmallLift();
  noFloorWorksWithOddCalibrations();
  eachSensorHasItsOwnCalibration();
  aSensorWithoutContrastIsRefused();
  saysWhereTheLineIs();
  theLowSensorDoesNotPullToOneSide();
  tellsFloorFromLineFromAllDark();
  theStoredRecordComesBack();
  aBadRecordIsRejected();
}
