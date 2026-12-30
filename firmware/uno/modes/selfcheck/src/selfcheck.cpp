#include "selfcheck.h"

namespace oc {

void SelfCheck::reset() {
  failed_ = 0U;
  untested_ = 0xFFU;
  power_[0] = 0U;
  power_[1] = 0U;
  rateMin_ = INT32_MAX;
  rateMax_ = INT32_MIN;
  for (uint8_t i = 0U; i < kLineSensorCount; ++i) {
    lineMin_[i] = UINT16_MAX;
    pulledUpMin_[i] = UINT16_MAX;
  }
}

void SelfCheck::judge(uint8_t part, bool passed) {
  untested_ = static_cast<uint8_t>(untested_ & ~part);
  if (!passed) {
    failed_ = static_cast<uint8_t>(failed_ | part);
  }
}

bool SelfCheck::camera(uint8_t& pan, uint8_t& tilt) const {
  if ((phase() != static_cast<uint8_t>(CheckPhase::kCamera)) || ((frames_ % config::kCheckCameraFrames) != 1U)) {
    return false;
  }
  pan = config::kCheckCentreDeg;
  tilt = config::kCheckCentreDeg;
  switch (frames_ / config::kCheckCameraFrames) {
    case 0U:
      pan = config::kCheckCentreDeg + config::kCheckCameraDeg;
      break;
    case 1U:
      pan = config::kCheckCentreDeg - config::kCheckCameraDeg;
      break;
    case 2U:
      tilt = config::kCheckCentreDeg + config::kCheckCameraDeg;
      break;
    case 3U:
      tilt = config::kCheckCentreDeg - config::kCheckCameraDeg;
      break;
    default:
      break;  // back to the centre
  }
  return true;
}

void SelfCheck::collect(const ModeInput& input, const CheckInput& parts) {
  for (uint8_t i = 0U; i < kLineSensorCount; ++i) {
    if (parts.lines.raw[i] < lineMin_[i]) {
      lineMin_[i] = parts.lines.raw[i];
    }
    if (wantsPulledUp() && (parts.pulledUp.raw[i] < pulledUpMin_[i])) {
      pulledUpMin_[i] = parts.pulledUp.raw[i];
    }
  }
  if (wantsPulledUp()) {
    if (input.rateCdps < rateMin_) {
      rateMin_ = input.rateCdps;
    }
    if (input.rateCdps > rateMax_) {
      rateMax_ = input.rateCdps;
    }
  }
}

// A real gyro's reading is never perfectly still, so one that is has frozen.
void SelfCheck::judgeGyro() {
  judge(kPartGyro, (rateMin_ != rateMax_) && (rateMin_ > -config::kCheckStillCdps) &&
                       (rateMax_ < config::kCheckStillCdps));
}

ModeStep SelfCheck::update(const ModeInput& input, const CheckInput& parts) {
  if (phase() == kWait) {  // a new run
    reset();
  }
  if (!active()) {
    return tracks(0, 0);  // not called then
  }
  if (!parts.driveAllowed) {
    // The supervisor holds the robot stopped, so only this can be reported.
    judge(kPartBattery, parts.batteryOk);
    return end(ModeResult::kChecked);
  }
  ModeStep step;
  if (!allowed(input, step) || !advance(input, step)) {
    return step;
  }
  collect(input, parts);
  uint16_t mm = 0U;
  switch (static_cast<CheckPhase>(phase())) {
    case CheckPhase::kSensors:
      if (input.gyro == SignalStatus::kError || input.gyro == SignalStatus::kInit) {
        judge(kPartGyro, false);
      }
      if (measured(mm)) {
        judge(kPartUltrasonic, mm > 0U);
        judge(kPartBattery, parts.batteryOk);
        if ((failed_ & kPartGyro) == 0U) {
          judgeGyro();
        }
        enter(CheckPhase::kCamera);
      }
      break;
    case CheckPhase::kCamera:
      if (frames_ >= (5U * config::kCheckCameraFrames)) {
        if (((failed_ & kPartGyro) != 0U) || input.noFloor) {
          return finish();  // nothing to confirm a turn with, or nothing to turn on
        }
        enter(CheckPhase::kLeftForward);
      }
      break;
    default:
      return turn(input);
  }
  return tracks(0, 0);
}

// One track by itself. Forward first, where the line sensors watch for an
// edge (S8), then back over the same ground.
ModeStep SelfCheck::turn(const ModeInput& input) {
  if ((input.gyro != SignalStatus::kValid) && (input.gyro != SignalStatus::kSubstitute)) {
    judge(kPartGyro, false);
    return finish();
  }
  if (input.noFloor) {
    return finish();
  }
  if (frames_ <= config::kSelfDriveSettleFrames) {
    startHeading_ = input.headingCdeg;
    return tracks(0, 0);
  }
  const bool left = phase() <= static_cast<uint8_t>(CheckPhase::kLeftBack);
  const bool back = (phase() == static_cast<uint8_t>(CheckPhase::kLeftBack)) ||
                    (phase() == static_cast<uint8_t>(CheckPhase::kRightBack));
  const uint8_t part = left ? kPartTrackLeft : kPartTrackRight;
  const uint8_t driven = static_cast<uint8_t>(frames_ - config::kSelfDriveSettleFrames);
  uint8_t power = static_cast<uint8_t>(config::kCheckStartPercent + driven);
  if (power > 100U) {
    power = 100U;
  }
  // The left track forward turns the robot right, which is negative.
  int32_t turned = headingError(input.headingCdeg, startHeading_);
  if (left != back) {
    turned = -turned;
  }
  if (turned >= config::kCheckTurnCdeg) {
    if (back) {
      judge(part, true);
    } else {
      power_[left ? 0U : 1U] = power;
      SelfDrive::enter(static_cast<uint8_t>(phase() + 1U));
      return tracks(0, 0);
    }
  } else if ((turned <= -config::kCheckTurnCdeg) || (driven >= config::kCheckTurnFrames)) {
    judge(part, false);  // the wrong way, or not at all
  } else {
    const int8_t percent = static_cast<int8_t>(back ? -static_cast<int8_t>(power) : static_cast<int8_t>(power));
    return tracks(left ? percent : static_cast<int8_t>(0), left ? static_cast<int8_t>(0) : percent);
  }
  if (!left) {
    return finish();
  }
  enter(CheckPhase::kRightForward);
  return tracks(0, 0);
}

// The line sensors come last: turning takes them off a line they stood on.
ModeStep SelfCheck::finish() {
  const bool turned = (untested_ & (kPartTrackLeft | kPartTrackRight)) == 0U;
  for (uint8_t i = 0U; i < kLineSensorCount; ++i) {
    const uint8_t part = static_cast<uint8_t>(kPartLineLeft << i);
    if (pulledUpMin_[i] >= config::kCheckOpenRaw) {
      judge(part, false);
    } else if (lineMin_[i] < config::kFloorLostMinRaw) {
      judge(part, true);
    } else if (turned) {
      judge(part, false);  // it never saw the floor
    } else {
      // Lifted, or perhaps on a line: this can't tell.
    }
  }
  return end(ModeResult::kChecked);
}

}  // namespace oc
