// The self-check (F20): the robot tests each part it can and says which
// passed. It stands still for the sensors, points the camera around, and then
// turns a little with each track by itself, confirmed by the gyro. The unit's
// README has the reasoning.
//
// It is a SelfDrive like the other modes, so the same rules start, stop and
// keep it alive, but it goes on without a gyro or a floor: finding out what
// doesn't work is its job.
#ifndef OC_SELFCHECK_H
#define OC_SELFCHECK_H

#include <stdint.h>

#include <line.h>
#include <selfdrive.h>

namespace oc {

namespace config {
// All proposed: tested only on the simulated robot in the unit tests.
// Standing still, the gyro may drift this much after its calibration.
const int16_t kCheckStillCdps = 300;       // 3 degrees a second
// With the pull-up on, an unconnected line sensor reads at least this. So does
// a connected one high in the air: 1016 to 1018 even without it. But without
// it, unconnected ones read low, 184 to 191 (both measured on 2026-12-31).
const uint16_t kCheckOpenRaw = 1015U;
// The camera takes this long for each of its positions, at the usual speed.
const uint8_t kCheckCameraFrames = 80U;
const uint8_t kCheckCentreDeg = 90U;       // straight ahead, as at power-on (F14)
const uint8_t kCheckCameraDeg = 30U;       // to each side of it
// A track has turned the robot when the gyro sees this much.
const int16_t kCheckTurnCdeg = 1000;       // 10 degrees
// Its power starts here and rises by 1 percent a frame, up to 100.
const uint8_t kCheckStartPercent = 25U;
const uint8_t kCheckTurnFrames = 150U;     // 1.5 s, then the track has failed
}  // namespace config

// The parts, as bits of the report. The numbers go out in its message and set
// the order of the LED's flashes.
enum CheckPart : uint8_t {
  kPartBattery = 0x01U,
  kPartGyro = 0x02U,
  kPartUltrasonic = 0x04U,
  kPartLineLeft = 0x08U,  // the next two bits are the middle and right ones
  kPartLineMiddle = 0x10U,
  kPartLineRight = 0x20U,
  kPartTrackLeft = 0x40U,
  kPartTrackRight = 0x80U,
};

// The numbers go out in the mode message.
enum class CheckPhase : uint8_t {
  kIdle = 0,
  kWait = 1,
  kSensors = 2,
  kCamera = 3,
  kLeftForward = 4,
  kLeftBack = 5,
  kRightForward = 6,
  kRightBack = 7,
};

// What the self-check needs beyond a mode's usual input.
struct CheckInput {
  bool driveAllowed;   // the battery and its reading let the robot drive (S9)
  bool batteryOk;      // a plausible reading, and not low
  LineReadings lines;
  LineReadings pulledUp;  // only used while wantsPulledUp()
};

class SelfCheck : public SelfDrive {
 public:
  // Call every frame, after the gyro and before the supervisor.
  ModeStep update(const ModeInput& input, const CheckInput& parts);

  // The line sensors should also be read with their pull-ups on this frame.
  bool wantsPulledUp() const { return phase() == static_cast<uint8_t>(CheckPhase::kSensors); }
  // True in the frames where the camera should start moving to pan and tilt.
  bool camera(uint8_t& pan, uint8_t& tilt) const;

  // The report, complete once update() has returned kChecked.
  uint8_t failed() const { return failed_; }
  uint8_t untested() const { return untested_; }
  // The power that turned the robot, in percent, 0 if none did. Forward.
  uint8_t leftPercent() const { return power_[0]; }
  uint8_t rightPercent() const { return power_[1]; }

 private:
  void enter(CheckPhase phase) { SelfDrive::enter(static_cast<uint8_t>(phase)); }
  void judge(uint8_t part, bool passed);
  void reset();
  void collect(const ModeInput& input, const CheckInput& parts);
  void judgeGyro();
  ModeStep turn(const ModeInput& input);
  ModeStep finish();

  uint8_t failed_ = 0U;
  uint8_t untested_ = 0U;
  uint8_t power_[2] = {0U, 0U};
  int16_t rateMin_ = 0;
  int16_t rateMax_ = 0;
  uint16_t lineMin_[kLineSensorCount] = {0U, 0U, 0U};
  uint16_t startHeading_ = 0U;
};

}  // namespace oc

#endif  // OC_SELFCHECK_H
