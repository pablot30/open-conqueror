#include "follow.h"

namespace oc {

ModeStep Follower::update(const ModeInput& input) {
  if (phase() == kWait) {  // a new run
    searched_ = false;
    lostFrames_ = 0U;
    seenFrames_ = 0U;
  }
  ModeStep step;
  if (!begin(input, step)) {
    return step;
  }
  uint16_t mm = 0U;
  switch (static_cast<FollowPhase>(phase())) {
    case FollowPhase::kFollow:
      // One missed echo is a substitute, several in a row an error. Only here:
      // a search may well turn past something that gives no echo.
      if ((input.ranging != SignalStatus::kValid) && (input.ranging != SignalStatus::kSubstitute)) {
        return end(ModeResult::kNoDistance);
      }
      return follow();
    case FollowPhase::kSearchLeft:
      return search(config::kFollowSearchDeg, input);
    case FollowPhase::kSearchRight:
      return search(-2 * config::kFollowSearchDeg, input);
    case FollowPhase::kCentre:
      if (turned(static_cast<int16_t>(side_ * config::kFollowCentreDeg), input, step)) {
        enter(FollowPhase::kLook);
      }
      return step;
    case FollowPhase::kLook:
    default:
      if (measured(mm)) {
        enter(FollowPhase::kFollow);
      }
      return tracks(0, 0);
  }
}

ModeStep Follower::follow() {
  if (!sees()) {
    seenFrames_ = 0U;
    ++lostFrames_;
    if (lostFrames_ >= config::kFollowLostFrames) {
      lostFrames_ = 0U;
      if (searched_) {
        return end(ModeResult::kLost);
      }
      searched_ = true;
      enter(FollowPhase::kSearchLeft);
    }
    return tracks(0, 0);
  }
  lostFrames_ = 0U;
  if (seenFrames_ < config::kFollowSettledFrames) {
    ++seenFrames_;
  } else {
    searched_ = false;
  }

  const uint16_t mm = filter_.value();
  const uint16_t change = (mm > progressMm_) ? static_cast<uint16_t>(mm - progressMm_)
                                             : static_cast<uint16_t>(progressMm_ - mm);
  if (change >= config::kFollowProgressMm) {
    progressMm_ = mm;
    progressFrames_ = 0U;
  } else if (progressFrames_ < config::kFollowProgressFrames) {
    ++progressFrames_;
  } else {
    // counted enough
  }
  if (mm < (config::kFollowDistanceMm + config::kFollowStuckErrorMm)) {
    // Close enough. If this little power doesn't move it, stand still rather
    // than push, until the object moves.
    if (progressFrames_ >= config::kFollowRestFrames) {
      progressFrames_ = config::kFollowRestFrames;
      return tracks(0, 0);
    }
  } else if (progressFrames_ >= config::kFollowProgressFrames) {
    return end(ModeResult::kStuck);
  } else {
    // still getting there, or following
  }

  // Never backward: nothing sees an edge behind the robot.
  if (mm <= (config::kFollowDistanceMm + config::kFollowToleranceMm)) {
    return tracks(0, 0);
  }
  const uint16_t error = static_cast<uint16_t>(mm - config::kFollowDistanceMm);
  uint16_t percent = static_cast<uint16_t>(config::kFollowStartPercent +
                                           ((error * 10U) / config::kFollowMmPerTenPercent));
  if (percent > speed_) {
    percent = speed_;
  }
  const int8_t speed = static_cast<int8_t>(percent);
  return tracks(speed, speed);
}

ModeStep Follower::search(int16_t degrees, const ModeInput& input) {
  ModeStep step;
  // Not before it turns: it has just lost the object where it is.
  if ((frames_ > config::kSelfDriveSettleFrames) && sees()) {
    side_ = (degrees > 0) ? static_cast<int8_t>(1) : static_cast<int8_t>(-1);
    enter(FollowPhase::kCentre);
    return tracks(0, 0);
  }
  if (turned(degrees, input, step)) {
    if (degrees < 0) {
      return end(ModeResult::kLost);
    }
    enter(FollowPhase::kSearchRight);
  }
  return step;
}

}  // namespace oc
