#include "linefollow.h"

#include <motion.h>

namespace oc {

namespace {

int32_t clamp(int32_t value, int32_t low, int32_t high) {
  if (value < low) {
    return low;
  }
  return (value > high) ? high : value;
}

}  // namespace

bool lineSpeedValid(int16_t percent) {
  return (percent >= static_cast<int16_t>(config::kLineMinSpeedPercent)) &&
         (percent <= static_cast<int16_t>(config::kLineMaxSpeedPercent));
}

void LineFollower::request(uint8_t id, uint8_t speedPercent, uint32_t nowMs) {
  if ((id == 0U) || !lineSpeedValid(static_cast<int16_t>(speedPercent))) {
    return;
  }
  if (id == id_) {
    if (active() && !local_) {
      commandMs_ = nowMs;  // a resend keeps it alive (S3)
    }
    return;  // a late resend of a finished run must not start it again
  }
  start(id, speedPercent, nowMs);
  local_ = false;
}

void LineFollower::startLocal(uint8_t speedPercent, uint32_t nowMs) {
  if (!lineSpeedValid(static_cast<int16_t>(speedPercent))) {
    return;
  }
  start(0U, speedPercent, nowMs);
  local_ = true;
}

void LineFollower::start(uint8_t id, uint8_t speedPercent, uint32_t nowMs) {
  id_ = id;
  speed_ = speedPercent;
  cancelled_ = false;
  headingKnown_ = false;
  startMs_ = nowMs;
  commandMs_ = nowMs;
  turned_ = 0;
  side_ = 1;
  searches_ = 0U;
  substituteFrames_ = 0U;
  position_ = {LineSeen::kNone, 0, {0U, 0U, 0U}};
  sweep_.reset();
  enter(LinePhase::kWait);
}

void LineFollower::cancel() {
  if (active()) {
    cancelled_ = true;
  } else {
    id_ = 0U;  // the finished run's id may start a new one now
  }
}

void LineFollower::enter(LinePhase phase) {
  phase_ = phase;
  frames_ = 0U;
  powerSum_ = 0;
  aim_ = 0;
  noLineFrames_ = 0U;
  allDarkFrames_ = 0U;
  foundFrames_ = 0U;
  stuckFrames_ = 0U;
}

void LineFollower::enterSpin(LinePhase phase, int8_t direction) {
  enter(phase);
  direction_ = direction;
  powerSum_ = direction * config::kLineSpinStartPermille * config::kLineKiDivisor;
}

LineStep LineFollower::end(LineResult result, bool stop) {
  phase_ = LinePhase::kIdle;
  cancelled_ = false;
  return {false, 0, 0, commandMs_, stop, false, result};
}

LineStep LineFollower::tracks(int32_t left, int32_t right) const {
  return {true, static_cast<int8_t>(left), static_cast<int8_t>(right), commandMs_, false, false, LineResult::kNone};
}

bool LineFollower::gyroUsable(SignalStatus status) {
  if (status == SignalStatus::kValid) {
    substituteFrames_ = 0U;
    return true;
  }
  if ((status == SignalStatus::kSubstitute) && (substituteFrames_ < config::kLineSubstituteFrames)) {
    ++substituteFrames_;
    return true;
  }
  return false;
}

// PI on the turn rate. Returns the power that turns the robot, positive
// left, and counts the frames in which full power hardly turns it (S7).
int32_t LineFollower::control(int32_t aimCdps, int32_t rateCdps, int32_t forward, int32_t limit) {
  const int32_t error = aimCdps - rateCdps;
  powerSum_ = clamp(powerSum_ + error, -limit * config::kLineKiDivisor, limit * config::kLineKiDivisor);
  const int32_t integral = powerSum_ / config::kLineKiDivisor;
  const int32_t direction = (aimCdps < 0) ? -1 : 1;
  const bool turns = (rateCdps * direction * config::kTurnStuckFraction) >= (aimCdps * direction);
  if ((aimCdps != 0) && !turns && ((integral * direction) >= limit)) {
    ++stuckFrames_;
  } else {
    stuckFrames_ = 0U;
  }
  return clamp(forward + integral + (error / config::kLineKpDivisor), -limit, limit);
}

LineStep LineFollower::update(const LineInput& input) {
  if (!active()) {
    return {false, 0, 0, commandMs_, false, false, LineResult::kNone};
  }
  // Without this, asking for zero on both tracks could stand in for the
  // neutral command that releases a stop (S1, S5).
  if (cancelled_ || !input.driving) {
    return end(LineResult::kStopped, false);
  }
  if (local_) {
    commandMs_ = input.nowMs;  // no computer to go quiet
  }
  if (!gyroUsable(input.gyro)) {
    return end(LineResult::kNoGyro, true);
  }
  if (headingKnown_) {
    turned_ += headingError(input.headingCdeg, lastHeading_);
  }
  lastHeading_ = input.headingCdeg;
  headingKnown_ = true;

  if (phase_ == LinePhase::kWait) {
    turned_ = 0;
    if ((input.nowMs - startMs_) >= config::kLineStartDelayMs) {
      enterSpin(LinePhase::kSweepLeft, 1);
    }
    return tracks(0, 0);
  }

  ++frames_;
  if ((phase_ == LinePhase::kSweepLeft) || (phase_ == LinePhase::kSweepRight)) {
    sweep_.add(input.readings);
    return spin(input);
  }

  position_ = locateLine(input.readings, sweep_.calibration());
  if (position_.seen == LineSeen::kAllDark) {
    ++allDarkFrames_;
    if (allDarkFrames_ >= config::kLineAllDarkFrames) {
      return end(LineResult::kNoFloor, true);
    }
  } else {
    allDarkFrames_ = 0U;
  }
  return (phase_ == LinePhase::kFollow) ? follow(input) : spin(input);
}

LineStep LineFollower::spin(const LineInput& input) {
  if (frames_ > config::kLineSpinMaxFrames) {
    return end(LineResult::kTimedOut, true);
  }
  const bool sweeping = (phase_ == LinePhase::kSweepLeft) || (phase_ == LinePhase::kSweepRight);
  bool calibrated = false;
  if (!sweeping) {
    if (position_.seen == LineSeen::kLine) {
      side_ = (position_.tenthMm < 0) ? static_cast<int8_t>(-1) : static_cast<int8_t>(1);
      ++foundFrames_;
      if (foundFrames_ >= config::kLineFoundFrames) {
        enter(LinePhase::kFollow);
        return follow(input);
      }
    } else {
      foundFrames_ = 0U;
    }
  }

  const int32_t limit = sweeping || (phase_ == LinePhase::kReturn) ? config::kLineSweepCdeg : config::kLineSearchCdeg;
  if ((turned_ * direction_) >= limit) {
    const int8_t back = static_cast<int8_t>(-direction_);
    switch (phase_) {
      case LinePhase::kSweepLeft:
        enterSpin(LinePhase::kSweepRight, back);
        break;
      case LinePhase::kSweepRight:
        if (!lineCalibrationValid(sweep_.calibration())) {
          return end(LineResult::kNoContrast, true);
        }
        calibrated = true;
        enterSpin(LinePhase::kReturn, back);
        break;
      case LinePhase::kSearchFirst:
        enterSpin(LinePhase::kSearchSecond, back);
        break;
      default:
        return end(LineResult::kLost, true);
    }
  }

  const int32_t power = control(direction_ * config::kLineSpinRateCdps, input.rateCdps, 0,
                                config::kLineSpinMaxPermille) / 10;
  if (stuckFrames_ >= config::kLineStuckFrames) {
    return end(LineResult::kStuck, true);
  }
  LineStep step = tracks(-power, power);
  step.calibrated = calibrated;
  return step;
}

LineStep LineFollower::follow(const LineInput& input) {
  if (position_.seen == LineSeen::kLine) {
    noLineFrames_ = 0U;
    aim_ = clamp(position_.tenthMm * config::kLineRatePerTenthMm, -config::kLineMaxRateCdps,
                 config::kLineMaxRateCdps);
    if (position_.tenthMm != 0) {
      side_ = (position_.tenthMm < 0) ? static_cast<int8_t>(-1) : static_cast<int8_t>(1);
    }
    if (frames_ >= config::kLineSettledFrames) {
      searches_ = 0U;
    }
  } else if (position_.seen == LineSeen::kNone) {
    ++noLineFrames_;  // a crease or a missed reading: keep turning as before, briefly
    if (noLineFrames_ >= config::kLineLostFrames) {
      if (searches_ >= config::kLineMaxSearches) {
        return end(LineResult::kLost, true);
      }
      ++searches_;
      turned_ = 0;
      enterSpin(LinePhase::kSearchFirst, side_);
      return spin(input);
    }
  } else {
    // All dark: a crossing. Keep turning as before until update() gives up.
  }

  const int32_t steer = control(aim_, input.rateCdps, aim_ / config::kLineForwardDivisor,
                                config::kLineSteerMaxPermille) / 10;
  if (stuckFrames_ >= config::kLineStuckFrames) {
    return end(LineResult::kStuck, true);
  }
  // With the inner track stopped, the robot can't turn tighter than half its
  // effective width, and pushing the outer track harder only speeds it up. So
  // the more turn it needs, the less it drives forward: at the fastest turn
  // rate it turns on the spot, with the inner track in reverse.
  const int32_t size = (aim_ < 0) ? -aim_ : aim_;
  int32_t speed = static_cast<int32_t>(speed_);
  if (size > config::kLineSlowFromCdps) {
    speed = (speed * (config::kLineMaxRateCdps - size)) / (config::kLineMaxRateCdps - config::kLineSlowFromCdps);
  }
  const int32_t left = clamp(speed - steer, -100, 100);
  const int32_t right = clamp(speed + steer, -100, 100);
  return tracks(left, right);
}

}  // namespace oc
