#include "scan.h"

namespace oc {

ModeStep Scanner::update(const ModeInput& input) {
  if (phase() == kWait) {  // a new run
    turnedCdeg_ = 0;
    lastHeading_ = input.headingCdeg;
  }
  ModeStep step;
  const bool turning = begin(input, step);
  turnedCdeg_ += headingError(input.headingCdeg, lastHeading_);
  lastHeading_ = input.headingCdeg;
  if (input.echo) {
    readingMm_ = input.distanceMm;
  }
  if (input.echo || (readingMm_ == 0U)) {
    angleCdeg_ = turnedCdeg_;
  }
  if (turning && turned(config::kScanHalfDeg, input, step, config::kScanTurnDps)) {
    if (phase() == static_cast<uint8_t>(ScanPhase::kSecondHalf)) {
      return end(ModeResult::kScanned);
    }
    enter(static_cast<uint8_t>(ScanPhase::kSecondHalf));
  }
  return step;
}

}  // namespace oc
