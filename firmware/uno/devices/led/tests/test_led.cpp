#include "check.h"
#include "led.h"

using oc::LedMode;
using oc::Rgb;

namespace {

const uint8_t kMax = oc::config::kLedMaxLevel;

void standbyBreathesViolet() {  // F5
  const Rgb dim = oc::ledColor(LedMode::kStandby, 0U);
  const Rgb bright = oc::ledColor(LedMode::kStandby, oc::config::kLedBreathPeriodMs / 2U);
  const Rgb again = oc::ledColor(LedMode::kStandby, oc::config::kLedBreathPeriodMs);
  CHECK(dim.red == dim.blue && dim.green == 0U);
  CHECK(dim.red == 2U);
  CHECK(bright.red == kMax && bright.blue == kMax && bright.green == 0U);
  CHECK(again == dim);
}

void lowBatteryFlashesRed() {  // F15
  const Rgb on = oc::ledColor(LedMode::kBatteryLow, 0U);
  const Rgb off = oc::ledColor(LedMode::kBatteryLow, oc::config::kLedLowFlashPeriodMs / 2U);
  CHECK(on.red == kMax && on.green == 0U && on.blue == 0U);
  CHECK(off.red == 0U && off.green == 0U && off.blue == 0U);
}

void criticalFlashesFaster() {  // F15
  CHECK(oc::config::kLedCriticalFlashPeriodMs < oc::config::kLedLowFlashPeriodMs);
  CHECK(oc::ledColor(LedMode::kBatteryCritical, 0U).red == kMax);
  CHECK(oc::ledColor(LedMode::kBatteryCritical, oc::config::kLedCriticalFlashPeriodMs / 2U).red == 0U);
}

void neverBrighterThanTheLimit() {
  for (uint32_t t = 0U; t < 6000U; t += 7U) {
    const Rgb c = oc::ledColor(LedMode::kStandby, t);
    CHECK(c.red <= kMax && c.blue <= kMax && c.green == 0U);
  }
}

void drivingAndOff() {
  const Rgb driving = oc::ledColor(LedMode::kDriving, 1234U);
  CHECK(driving.red == kMax / 2U && driving.blue == kMax / 2U && driving.green == 0U);
  const Rgb off = oc::ledColor(LedMode::kOff, 1234U);
  CHECK(off.red == 0U && off.green == 0U && off.blue == 0U);
}

void lineTrackingIsGreen() {  // F6
  const Rgb c = oc::ledColor(LedMode::kLineTracking, 1234U);
  CHECK(c.red == 0U && c.green == kMax / 2U && c.blue == 0U);
}

void avoidingIsYellow() {  // F7
  const Rgb c = oc::ledColor(LedMode::kAvoiding, 1234U);
  CHECK(c.red == kMax / 2U && c.green == kMax / 2U && c.blue == 0U);
}

void followingIsBlue() {  // F8
  const Rgb c = oc::ledColor(LedMode::kFollowing, 1234U);
  CHECK(c.red == 0U && c.green == 0U && c.blue == kMax / 2U);
}

void scanningIsCyan() {  // F21
  const Rgb c = oc::ledColor(LedMode::kScanning, 1234U);
  CHECK(c.red == 0U && c.green == kMax / 2U && c.blue == kMax / 2U);
}

void checkingShowsEachColour() {  // F20
  const Rgb red = oc::ledColor(LedMode::kChecking, 100U);
  const Rgb green = oc::ledColor(LedMode::kChecking, 600U);
  const Rgb blue = oc::ledColor(LedMode::kChecking, 1100U);
  CHECK(red.red > 0U && red.green == 0U && red.blue == 0U);
  CHECK(green.red == 0U && green.green > 0U && green.blue == 0U);
  CHECK(blue.red == 0U && blue.green == 0U && blue.blue > 0U);
}

void theReportFlashesOncePerPart() {  // F20
  const uint8_t failed = 0x02U;
  const uint8_t untested = 0x80U;
  for (uint32_t part = 0U; part < 8U; ++part) {
    const Rgb lit = oc::ledReport(failed, untested, (part * 1000U) + 100U);
    const Rgb gap = oc::ledReport(failed, untested, (part * 1000U) + 600U);
    CHECK((lit.red > 0U) == ((part == 1U) || (part == 7U)));  // red, and yellow
    CHECK((lit.green > 0U) == (part != 1U));
    CHECK(gap.red == 0U && gap.green == 0U && gap.blue == 0U);
  }
  const Rgb after = oc::ledReport(0xFFU, 0U, 8000U);
  CHECK(after.red == 0U && after.green == 0U);
}

}  // namespace

void runUnitTests() {
  checkingShowsEachColour();
  theReportFlashesOncePerPart();
  followingIsBlue();
  scanningIsCyan();
  avoidingIsYellow();
  standbyBreathesViolet();
  lowBatteryFlashesRed();
  criticalFlashesFaster();
  neverBrighterThanTheLimit();
  drivingAndOff();
  lineTrackingIsGreen();
}
