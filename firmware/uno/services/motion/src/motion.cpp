#include "motion.h"

namespace oc {

namespace {

const int32_t kFramesPerSecond = 100;
const int32_t kCentidegreesPerDegree = 100;

int32_t clamp(int32_t value, int32_t low, int32_t high) {
  if (value < low) {
    return low;
  }
  return (value > high) ? high : value;
}

}  // namespace

int32_t headingError(uint16_t to, uint16_t from) {
  int32_t difference = static_cast<int32_t>(to) - static_cast<int32_t>(from);
  if (difference >= 18000) {
    difference -= 36000;
  } else if (difference < -18000) {
    difference += 36000;
  } else {
    // already the short way round
  }
  return difference;
}

void HeadingHold::reset() {
  captured_ = false;
  integral_ = 0;
  correction_ = 0;
  substituteFrames_ = 0U;
}

HoldOutput HeadingHold::update(const HoldInput& input) {
  const bool straight = input.driving && (input.left == input.right) &&
                        ((input.left >= config::kHoldMinSpeedPercent) ||
                         (input.left <= -config::kHoldMinSpeedPercent));
  if (!straight) {
    reset();
    direction_ = 0;
    state_ = HoldState::kOff;
    return {0, state_};
  }
  const int8_t direction = (input.left > 0) ? static_cast<int8_t>(1) : static_cast<int8_t>(-1);
  if (direction != direction_) {
    reset();  // forward to backward is a new command: hold the new heading
    direction_ = direction;
  }

  switch (input.gyro) {
    case SignalStatus::kValid:
      substituteFrames_ = 0U;
      if (!captured_) {
        // The start of the run, or the gyro came back: hold the heading
        // the robot has now.
        captured_ = true;
        target_ = input.headingCdeg;
        integral_ = 0;
        correction_ = 0;
      } else {
        const int32_t error = headingError(target_, input.headingCdeg);
        const int32_t integralLimit =
            (static_cast<int32_t>(config::kHoldMaxCorrectionPermille) * kCentidegreesPerDegree * kFramesPerSecond) /
            static_cast<int32_t>(config::kHoldKiPermillePerDegSec);
        const int32_t proportional = (error * config::kHoldKpPermillePerDeg) / kCentidegreesPerDegree;
        const int32_t candidate = clamp(integral_ + error, -integralLimit, integralLimit);
        const int32_t withCandidate = proportional + ((candidate * config::kHoldKiPermillePerDegSec) /
                                                      (kCentidegreesPerDegree * kFramesPerSecond));
        // No wind-up: while the output is at its limit, the integral stops
        // growing in the direction that keeps it there.
        const bool saturated = (withCandidate > config::kHoldMaxCorrectionPermille) ||
                               (withCandidate < -config::kHoldMaxCorrectionPermille);
        const bool growsSaturation = ((withCandidate > 0) && (error > 0)) || ((withCandidate < 0) && (error < 0));
        if (!(saturated && growsSaturation)) {
          integral_ = candidate;
        }
        const int32_t integralTerm = (integral_ * config::kHoldKiPermillePerDegSec) /
                                     (kCentidegreesPerDegree * kFramesPerSecond);
        correction_ = static_cast<int16_t>(clamp(proportional + integralTerm, -config::kHoldMaxCorrectionPermille,
                                                 config::kHoldMaxCorrectionPermille));
      }
      state_ = HoldState::kHolding;
      break;

    case SignalStatus::kSubstitute:
      // A substitute heading integrates the last rate: good for a moment.
      if (captured_ && (substituteFrames_ < config::kHoldSubstituteFrames)) {
        ++substituteFrames_;
        state_ = HoldState::kSubstitute;  // keeps the last correction
      } else {
        reset();
        state_ = HoldState::kNoGyro;
      }
      break;

    case SignalStatus::kInit:
    case SignalStatus::kError:
    case SignalStatus::kNotAvailable:
    default:
      reset();
      state_ = HoldState::kNoGyro;
      break;
  }
  return {correction_, state_};
}

}  // namespace oc

namespace oc {

namespace {

int32_t magnitude(int32_t value) { return (value < 0) ? -value : value; }

}  // namespace

bool moveRequestValid(const MoveRequest& request) {
  if (request.id == 0U) {
    return false;
  }
  if (request.kind == MoveKind::kTurn) {
    return (request.value != 0) && (request.value >= -config::kTurnMaxDeg) &&
           (request.value <= config::kTurnMaxDeg) && (request.speed >= config::kTurnMinDps) &&
           (request.speed <= config::kTurnMaxDps);
  }
  if (request.kind == MoveKind::kStraight) {
    return (request.value >= 1) && (request.value <= config::kStraightMaxDs) && (request.speed != 0) &&
           (request.speed >= -100) && (request.speed <= 100);
  }
  return false;
}

void Mover::request(const MoveRequest& request, uint32_t nowMs) {
  if (!moveRequestValid(request)) {
    return;
  }
  if (request.id == request_.id) {
    if (active_) {
      refreshMs_ = nowMs;  // a resend of the running move: keeps it alive (S3)
    }
    return;  // a resend of a finished move must not start it again
  }
  request_ = request;
  active_ = true;
  cancelled_ = false;
  started_ = false;
  startMs_ = nowMs;
  refreshMs_ = nowMs;
  turned_ = 0;
  powerSum_ = config::kTurnStartPermille * config::kTurnKiDivisor;
  frames_ = 0U;
  stuckFrames_ = 0U;
  substituteFrames_ = 0U;
  headingKnown_ = false;
}

void Mover::cancel() {
  if (active_) {
    cancelled_ = true;
  } else {
    request_.id = 0U;  // the finished move's id may start a new move now
  }
}

MoveStep Mover::end(MoveResult result, bool stop) {
  active_ = false;
  cancelled_ = false;
  return {false, 0, 0, refreshMs_, stop, result};
}

MoveStep Mover::update(const MoveInput& input) {
  if (!active_) {
    return {false, 0, 0, refreshMs_, false, MoveResult::kNone};
  }
  if (cancelled_ || (started_ && !input.driving)) {
    return end(MoveResult::kStopped, false);  // a stop, the link timeout, the battery or another command
  }

  // The gyro counts while valid, and briefly while a substitute (A5).
  bool gyroUsable = false;
  if (input.gyro == SignalStatus::kValid) {
    substituteFrames_ = 0U;
    gyroUsable = true;
  } else if ((input.gyro == SignalStatus::kSubstitute) && (substituteFrames_ < config::kHoldSubstituteFrames)) {
    ++substituteFrames_;
    gyroUsable = true;
  } else {
    // not usable
  }
  if (gyroUsable) {
    if (headingKnown_) {
      turned_ += headingError(input.headingCdeg, lastHeading_);
    }
    lastHeading_ = input.headingCdeg;
    headingKnown_ = true;
  }

  if (request_.kind == MoveKind::kTurn) {
    if (!gyroUsable) {
      return end(MoveResult::kNoGyro, true);
    }
    return turn(input);
  }

  // Straight: heading hold keeps it straight, as for any straight run.
  if ((input.nowMs - startMs_) >= (static_cast<uint32_t>(request_.value) * 100U)) {
    return end(MoveResult::kDone, true);
  }
  started_ = true;
  const int8_t percent = static_cast<int8_t>(request_.speed);
  return {true, percent, percent, refreshMs_, false, MoveResult::kNone};
}

MoveStep Mover::turn(const MoveInput& input) {
  ++frames_;
  if (frames_ > config::kTurnMaxFrames) {
    return end(MoveResult::kTimedOut, true);
  }
  const int32_t remaining = (static_cast<int32_t>(request_.value) * 100) - turned_;
  const int32_t distance = magnitude(remaining);
  if (distance <= config::kTurnToleranceCdeg) {
    return end(MoveResult::kDone, true);
  }
  const int32_t direction = (remaining > 0) ? 1 : -1;

  // Aim for a rate that falls as the target nears, within the limits.
  int32_t aim = distance * config::kTurnSlowdownPerSecond;
  if (aim < config::kTurnMinRateCdps) {
    aim = config::kTurnMinRateCdps;
  }
  const int32_t fastest = static_cast<int32_t>(request_.speed) * 100;
  if (aim > fastest) {
    aim = fastest;
  }

  // PI on the turn rate, measured in the direction of the turn.
  const int32_t measured = input.rateCdps * direction;
  const int32_t error = aim - measured;
  powerSum_ = clamp(powerSum_ + error, 0, config::kTurnMaxPermille * config::kTurnKiDivisor);
  const int32_t power = powerSum_ / config::kTurnKiDivisor;
  const int32_t output = clamp(power + (error / config::kTurnKpDivisor), 0, config::kTurnMaxPermille);

  // Stuck: full power, and it hardly turns (S7).
  if ((power >= config::kTurnMaxPermille) && ((measured * config::kTurnStuckFraction) < aim)) {
    ++stuckFrames_;
    if (stuckFrames_ >= config::kTurnStuckFrames) {
      return end(MoveResult::kStuck, true);
    }
  } else {
    stuckFrames_ = 0U;
  }

  // Counterclockwise (left) is the right track forward and the left back.
  const int8_t percent = static_cast<int8_t>(output / 10);
  if ((percent == 0) && !input.driving) {
    // Zero on both tracks is the neutral command that releases a stop (S1, S5).
    // Only a deliberate command may release it, never the controller, so ask
    // for nothing until there is power to ask for.
    return {false, 0, 0, refreshMs_, false, MoveResult::kNone};
  }
  started_ = true;
  const int8_t left = static_cast<int8_t>(-direction * percent);
  const int8_t right = static_cast<int8_t>(direction * percent);
  return {true, left, right, refreshMs_, false, MoveResult::kNone};
}

}  // namespace oc
