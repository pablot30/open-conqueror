#include "avoid.h"

namespace oc {

ModeStep Avoider::update(const ModeInput& input) {
  if (phase() == kWait) {  // a new run
    obstacles_ = 0U;
  }
  ModeStep step;
  if (!begin(input, step)) {
    return step;
  }
  uint16_t mm = 0U;
  switch (static_cast<AvoidPhase>(phase())) {
    case AvoidPhase::kDrive:
      return drive(input);
    case AvoidPhase::kTurnLeft:
      if (turned(config::kAvoidLookDeg, input, step)) {
        enter(AvoidPhase::kLookLeft);
      }
      return step;
    case AvoidPhase::kTurnRight:
      if (turned(-2 * config::kAvoidLookDeg, input, step)) {
        enter(AvoidPhase::kLookRight);
      }
      return step;
    case AvoidPhase::kTurnAway:
      if (turned(awayDeg_, input, step)) {
        enter(AvoidPhase::kLookAhead);
      }
      return step;
    case AvoidPhase::kLookLeft:
      if (measured(leftMm_)) {
        enter(AvoidPhase::kTurnRight);
      }
      break;
    case AvoidPhase::kLookRight:
      if (measured(mm)) {
        choose(mm);
      }
      break;
    case AvoidPhase::kLookAhead:
    default:
      if (measured(mm)) {
        enter(AvoidPhase::kDrive);
      }
      break;
  }
  return tracks(0, 0);
}

ModeStep Avoider::drive(const ModeInput& input) {
  // One missed echo is a substitute, several in a row an error.
  if ((input.ranging != SignalStatus::kValid) && (input.ranging != SignalStatus::kSubstitute)) {
    return end(ModeResult::kNoDistance);
  }
  if (!filter_.ready()) {
    frames_ = 0U;
    return tracks(0, 0);
  }
  const uint16_t mm = filter_.value();
  if (mm < config::kAvoidNearMm) {
    if (frames_ > config::kAvoidClearRunFrames) {
      obstacles_ = 0U;
    }
    ++obstacles_;
    if (obstacles_ >= config::kAvoidMaxObstacles) {
      return end(ModeResult::kBoxedIn);
    }
    enter(AvoidPhase::kTurnLeft);
    return tracks(0, 0);
  }

  // S7: driving towards something, the distance has to change.
  const uint16_t change = (mm > progressMm_) ? static_cast<uint16_t>(mm - progressMm_)
                                             : static_cast<uint16_t>(progressMm_ - mm);
  if ((frames_ <= 1U) || (mm >= config::kAvoidProgressRangeMm) || (change >= config::kAvoidProgressMm)) {
    progressMm_ = mm;
    progressFrames_ = 0U;
  } else {
    ++progressFrames_;
    if (progressFrames_ >= config::kAvoidProgressFrames) {
      return end(ModeResult::kStuck);
    }
  }
  const int8_t speed = static_cast<int8_t>(speed_);
  return tracks(speed, speed);
}

// The robot faces right now. Left is half a turn away, and back, the way it
// came, is a quarter turn further right.
void Avoider::choose(uint16_t rightMm) {
  if ((leftMm_ < config::kAvoidBlockedMm) && (rightMm < config::kAvoidBlockedMm)) {
    awayDeg_ = -config::kAvoidLookDeg;
  } else if (leftMm_ > (rightMm + config::kAvoidClearerByMm)) {
    awayDeg_ = 2 * config::kAvoidLookDeg;
  } else {
    enter(AvoidPhase::kDrive);  // it has just measured this way
    return;
  }
  enter(AvoidPhase::kTurnAway);
}

}  // namespace oc
