// Obstacle avoidance (F7): drives forward until something is near, looks left
// and right by turning, and goes on towards the clearer side. The unit's
// README has the reasoning.
#ifndef OC_AVOID_H
#define OC_AVOID_H

#include <stdint.h>

#include <selfdrive.h>

namespace oc {

namespace config {
// All proposed: chosen on the simulated robot, and partly tested on ours (README).
const uint16_t kAvoidNearMm = 200U;       // stops when something is nearer
const uint16_t kAvoidBlockedMm = 250U;    // a side nearer than this is blocked
const uint16_t kAvoidClearerByMm = 50U;   // worth turning back to the left for
const int16_t kAvoidLookDeg = 90;
const uint8_t kAvoidMaxObstacles = 3U;    // in a row, without a clear run in between
const uint8_t kAvoidClearRunFrames = 100U;
// S7: in this range the distance has to change by this much in this time.
const uint16_t kAvoidProgressRangeMm = 1500U;
const uint16_t kAvoidProgressMm = 10U;
const uint8_t kAvoidProgressFrames = 200U;
}  // namespace config

// The numbers go out in the mode message.
enum class AvoidPhase : uint8_t {
  kIdle = 0,
  kWait = 1,
  kDrive = 2,
  kTurnLeft = 3,
  kLookLeft = 4,
  kTurnRight = 5,
  kLookRight = 6,
  kTurnAway = 7,
  kLookAhead = 8,  // measures afresh before driving on
};

class Avoider : public SelfDrive {
 public:
  // Call every frame, after the gyro and before the supervisor.
  ModeStep update(const ModeInput& input);

 private:
  void enter(AvoidPhase phase) { SelfDrive::enter(static_cast<uint8_t>(phase)); }
  ModeStep drive(const ModeInput& input);
  void choose(uint16_t rightMm);

  uint8_t obstacles_ = 0U;
  uint16_t leftMm_ = 0U;
  int16_t awayDeg_ = 0;
  uint16_t progressMm_ = 0U;     // the distance when it last changed
  uint8_t progressFrames_ = 0U;  // since then
};

}  // namespace oc

#endif  // OC_AVOID_H
