// Follow (F8): keeps a set distance from the object ahead, and searches by
// turning both ways when it is lost. The unit's README has the reasoning.
#ifndef OC_FOLLOW_H
#define OC_FOLLOW_H

#include <stdint.h>

#include <selfdrive.h>

namespace oc {

namespace config {
// All proposed: tested only on the simulated robot in the unit tests.
const uint16_t kFollowDistanceMm = 200U;
const uint16_t kFollowToleranceMm = 20U;    // stands still up to this much further
const uint16_t kFollowRangeMm = 600U;       // further than this isn't followed
// Speed for the distance error: 1.5 cm/s for each centimetre. Below about 25%
// the tracks hardly move the robot, and each percent above adds about 1 cm/s,
// going by 10 cm/s at 35% and 15 cm/s at 40% on our floors.
const uint16_t kFollowStartPercent = 25U;
const uint16_t kFollowMmPerTenPercent = 67U;
const uint8_t kFollowLostFrames = 50U;      // this long without the object starts a search
const uint8_t kFollowSettledFrames = 100U;  // following this long earns another search
const int16_t kFollowSearchDeg = 90;        // each way
// The first echo comes from the edge of the beam: turn on a little to face it.
const int16_t kFollowCentreDeg = 10;
// S7: well short of the object and driving, but nothing changes. Following
// something that moves at a perfectly even speed looks the same, so this
// waits much longer than obstacle avoidance does.
const uint16_t kFollowStuckErrorMm = 50U;
const uint16_t kFollowProgressMm = 5U;
const uint16_t kFollowProgressFrames = 1000U;
const uint16_t kFollowRestFrames = 100U;    // near the object, stands still after this
}  // namespace config

// The numbers go out in the mode message.
enum class FollowPhase : uint8_t {
  kIdle = 0,
  kWait = 1,
  kFollow = 2,
  kSearchLeft = 3,
  kSearchRight = 4,
  kCentre = 5,
  kLook = 6,  // measures afresh before following again
};

class Follower : public SelfDrive {
 public:
  // Call every frame, after the gyro and before the supervisor.
  ModeStep update(const ModeInput& input);

 private:
  void enter(FollowPhase phase) { SelfDrive::enter(static_cast<uint8_t>(phase)); }
  bool sees() const { return filter_.ready() && (filter_.value() < config::kFollowRangeMm); }
  ModeStep follow();
  ModeStep search(int16_t degrees, const ModeInput& input);

  bool searched_ = false;     // since it last followed for a while
  int8_t side_ = 0;           // the way it was turning when it found the object
  uint8_t lostFrames_ = 0U;
  uint8_t seenFrames_ = 0U;
  uint16_t progressMm_ = 0U;  // the distance when it last changed
  uint16_t progressFrames_ = 0U;
};

}  // namespace oc

#endif  // OC_FOLLOW_H
