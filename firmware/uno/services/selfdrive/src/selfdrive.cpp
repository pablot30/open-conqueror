#include "selfdrive.h"

namespace oc {

bool modeRequestValid(int16_t mode, int16_t speedPercent) {
  return (mode >= static_cast<int16_t>(ModeId::kAvoid)) && (mode <= static_cast<int16_t>(ModeId::kCheck)) &&
         (speedPercent >= static_cast<int16_t>(config::kSelfDriveMinSpeedPercent)) &&
         (speedPercent <= static_cast<int16_t>(config::kSelfDriveMaxSpeedPercent));
}

void SelfDrive::request(uint8_t id, uint8_t speedPercent, uint32_t nowMs) {
  if (id == 0U) {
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

void SelfDrive::startLocal(uint8_t speedPercent, uint32_t nowMs) {
  start(0U, speedPercent, nowMs);
  local_ = true;
}

void SelfDrive::start(uint8_t id, uint8_t speedPercent, uint32_t nowMs) {
  id_ = id;
  speed_ = speedPercent;
  cancelled_ = false;
  substituteFrames_ = 0U;
  startMs_ = nowMs;
  commandMs_ = nowMs;
  filter_.reset();
  enter(kWait);
}

void SelfDrive::cancel() {
  if (active()) {
    cancelled_ = true;
  } else {
    id_ = 0U;  // the finished run's id may start a new one now
  }
}

void SelfDrive::enter(uint8_t phase) {
  phase_ = phase;
  frames_ = 0U;
}

ModeStep SelfDrive::end(ModeResult result) {
  phase_ = kIdle;
  cancelled_ = false;
  return {false, 0, 0, commandMs_, result != ModeResult::kStopped, result};
}

ModeStep SelfDrive::tracks(int8_t left, int8_t right) const {
  return {true, left, right, commandMs_, false, ModeResult::kNone};
}

bool SelfDrive::begin(const ModeInput& input, ModeStep& step) {
  step = {false, 0, 0, commandMs_, false, ModeResult::kNone};
  if (!active()) {
    return false;
  }
  // Checked before the supervisor's state, which is a stop by then too.
  if (input.noFloor && !cancelled_) {
    step = end(ModeResult::kNoFloor);
    return false;
  }
  if (!allowed(input, step)) {
    return false;
  }
  if (input.gyro == SignalStatus::kValid) {
    substituteFrames_ = 0U;
  } else if ((input.gyro == SignalStatus::kSubstitute) && (substituteFrames_ < config::kHoldSubstituteFrames)) {
    ++substituteFrames_;
  } else {
    step = end(ModeResult::kNoGyro);
    return false;
  }
  return advance(input, step);
}

bool SelfDrive::allowed(const ModeInput& input, ModeStep& step) {
  // Without this, asking for zero on both tracks could stand in for the
  // neutral command that releases a stop (S1, S5).
  if (cancelled_ || !input.driving) {
    step = end(ModeResult::kStopped);
    return false;
  }
  return true;
}

bool SelfDrive::advance(const ModeInput& input, ModeStep& step) {
  if (local_) {
    commandMs_ = input.nowMs;  // no computer to go quiet
  }
  if (input.echo) {
    filter_.add(input.distanceMm);
  }
  if (frames_ < UINT16_MAX) {
    ++frames_;
  }
  if (phase_ == kWait) {
    if ((input.nowMs - startMs_) >= config::kSelfDriveStartDelayMs) {
      enter(kFirst);
    }
    step = tracks(0, 0);
    return false;
  }
  return true;
}

bool SelfDrive::turned(int16_t degrees, const ModeInput& input, ModeStep& step) {
  step = tracks(0, 0);
  if (frames_ <= config::kSelfDriveSettleFrames) {
    return false;
  }
  if (frames_ == (config::kSelfDriveSettleFrames + 1U)) {
    turnId_ = (turnId_ == 1U) ? 2U : 1U;  // a new id starts a new turn
    turner_.request({turnId_, MoveKind::kTurn, degrees, config::kSelfDriveTurnDps}, input.nowMs);
  }
  // The turn's own stop isn't passed on: the mode brakes and carries on.
  const MoveStep turn = turner_.update({input.nowMs, input.driving, input.headingCdeg, input.rateCdps, input.gyro});
  switch (turn.result) {
    case MoveResult::kNone:
      step = tracks(turn.left, turn.right);
      return false;
    case MoveResult::kDone:
      return true;
    case MoveResult::kNoGyro:
      step = end(ModeResult::kNoGyro);
      return false;
    default:
      step = end(ModeResult::kStuck);
      return false;
  }
}

bool SelfDrive::measured(uint16_t& mm) {
  if (frames_ <= config::kSelfDriveSettleFrames) {
    filter_.reset();
    return false;
  }
  if (filter_.ready()) {
    mm = filter_.value();
    return true;
  }
  mm = 0U;
  return frames_ > (config::kSelfDriveSettleFrames + config::kSelfDriveMeasureFrames);
}

}  // namespace oc
