// Scan (F21): one slow turn on the spot, to the left, with the distance at
// each angle. The unit's README has the reasoning.
#ifndef OC_SCAN_H
#define OC_SCAN_H

#include <stdint.h>

#include <selfdrive.h>

namespace oc {

namespace config {
// Proposed: tested only on the simulated robot in the unit tests. A reading
// every 0.1 s is one every 3 degrees, and the beam is about 30 wide.
const int16_t kScanTurnDps = 30;
// Two of these make the whole turn. In one go it could take longer than the
// 10 s a turn may last (kTurnMaxFrames).
const int16_t kScanHalfDeg = 180;
}  // namespace config

// The numbers go out in the mode message.
enum class ScanPhase : uint8_t {
  kIdle = 0,
  kWait = 1,
  kFirstHalf = 2,
  kSecondHalf = 3,
};

class Scanner : public SelfDrive {
 public:
  // Call every frame, after the gyro and before the supervisor.
  ModeStep update(const ModeInput& input);

  // How far it has turned since the start, in degrees, positive left. With a
  // reading, it is where the robot faced when that came.
  int16_t angleDeg() const { return static_cast<int16_t>(angleCdeg_ / 100); }
  // The newest distance since reported(), or 0 if no echo has come since.
  uint16_t readingMm() const { return readingMm_; }
  void reported() { readingMm_ = 0U; }

 private:
  int32_t turnedCdeg_ = 0;
  int32_t angleCdeg_ = 0;
  uint16_t lastHeading_ = 0U;
  uint16_t readingMm_ = 0U;
};

}  // namespace oc

#endif  // OC_SCAN_H
