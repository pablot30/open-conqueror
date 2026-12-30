#include "safety.h"

namespace oc {

namespace {

// In 16 bits, which is enough for 100 percent of the highest limit, 255, and
// for the trim: 60 permille of it.
int16_t scale(int8_t percent, uint16_t pwmLimit) {
  return static_cast<int16_t>((percent * static_cast<int16_t>(pwmLimit)) / 100);
}

int16_t clampPwm(int16_t pwm, uint16_t pwmLimit) {
  const int16_t limit = static_cast<int16_t>(pwmLimit);
  if (pwm > limit) {
    return limit;
  }
  return (pwm < -limit) ? static_cast<int16_t>(-limit) : pwm;
}

}  // namespace

void SafetySupervisor::drive(int8_t leftPercent, int8_t rightPercent, uint32_t nowMs) {
  if (!armed_) {
    if ((leftPercent != 0) || (rightPercent != 0)) {
      return;  // still holding a stop, or standby since power-on
    }
    armed_ = true;
  }
  state_ = DriveState::kDriving;
  leftPercent_ = leftPercent;
  rightPercent_ = rightPercent;
  lastCommandMs_ = nowMs;
  linkTimedOut_ = false;
}

void SafetySupervisor::setTrim(int16_t permille) {
  if (permille > config::kMaxTrimPermille) {
    permille = config::kMaxTrimPermille;
  } else if (permille < -config::kMaxTrimPermille) {
    permille = static_cast<int16_t>(-config::kMaxTrimPermille);
  } else {
    // within the limit
  }
  trimPermille_ = permille;
}

void SafetySupervisor::stop() {
  armed_ = false;
  trimPermille_ = 0;
  if (state_ == DriveState::kDriving) {
    state_ = DriveState::kStopped;
  }
  leftPercent_ = 0;
  rightPercent_ = 0;
}

MotorOutput SafetySupervisor::update(uint32_t nowMs, uint16_t pwmLimit, bool driveAllowed) {
  if (state_ == DriveState::kDriving) {
    // Unsigned subtraction stays correct when millis() wraps around.
    if ((nowMs - lastCommandMs_) > config::kLinkTimeoutMs) {
      linkTimedOut_ = true;
      stop();
    } else if (!driveAllowed || (noFloor_ && ((leftPercent_ > 0) || (rightPercent_ > 0)))) {
      stop();
    } else {
      // Keep driving.
    }
  }

  MotorOutput output;
  output.enabled = (state_ != DriveState::kStandby);
  if (pwmLimit > 255U) {
    pwmLimit = 255U;
  }
  int16_t left = scale(leftPercent_, pwmLimit);
  int16_t right = scale(rightPercent_, pwmLimit);
  if ((state_ == DriveState::kDriving) && ((leftPercent_ != 0) || (rightPercent_ != 0))) {
    const int16_t trim = static_cast<int16_t>((trimPermille_ * static_cast<int16_t>(pwmLimit)) / 1000);
    left = clampPwm(static_cast<int16_t>(left - trim), pwmLimit);
    right = clampPwm(static_cast<int16_t>(right + trim), pwmLimit);
  }
  output.left = left;
  output.right = right;
  return output;
}

}  // namespace oc
