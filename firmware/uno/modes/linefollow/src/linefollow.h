// Line tracking (F6): turns over the line to calibrate the sensors, follows
// the line, and searches by a set angle each way when it loses it.
//
// Two loops. The outer one turns the line's position into a turn rate; the
// inner one is a PI controller that makes the gyro measure that rate, so the
// surface, the battery and uneven tracks matter less. The sensors sit ahead
// of the turning centre, which damps the outer loop, so it needs no
// derivative term. The unit's README has the reasoning.
//
// Like a move, it never sets the motors: it asks the safety supervisor.
#ifndef OC_LINEFOLLOW_H
#define OC_LINEFOLLOW_H

#include <stdint.h>

#include <diagnostics.h>
#include <line.h>

namespace oc {

namespace config {
// All proposed: tested only on the simulated robot in the unit tests.
const uint32_t kLineStartDelayMs = 1000U;    // stands still first (S6), hands off
const int32_t kLineSweepCdeg = 6000;         // each way, to calibrate
const int32_t kLineSpinRateCdps = 6000;      // sweeps and searches
const int32_t kLineSearchCdeg = 10000;       // each way: past a 90 degree corner
// Turn rate per tenth of a millimetre of position, 4v/L^2 for v = 10 cm/s
// and L = 6.2 cm from the sensors to the middle of the tracks on the ground,
// read off a photo with a ruler (2026-12-29): 6 to 6.5 cm.
const int32_t kLineRatePerTenthMm = 60;
const int32_t kLineMaxRateCdps = 9000;
const int32_t kLineSlowFromCdps = 2500;      // slows down for turns faster than this
const uint8_t kLineLostFrames = 10U;         // this long without a line starts a search
const uint8_t kLineAllDarkFrames = 30U;      // this long all dark is no floor
const uint8_t kLineFoundFrames = 2U;
const uint8_t kLineMaxSearches = 3U;         // without following for a second in between
const uint8_t kLineSettledFrames = 100U;
const uint16_t kLineSpinMaxFrames = 1000U;
const uint8_t kLineStuckFrames = 100U;
// Rate controller, in tenths of a percent of track power, as for moves.
const int32_t kLineSpinStartPermille = 400;
const int32_t kLineSpinMaxPermille = 1000;
const int32_t kLineSteerMaxPermille = 1000;  // each side of the speed asked for
const int32_t kLineKpDivisor = 30;
const int32_t kLineKiDivisor = 2000;
const int32_t kLineForwardDivisor = 50;
const uint8_t kLineSubstituteFrames = 20U;   // the gyro, as for heading hold
const uint8_t kLineMinSpeedPercent = 15U;
const uint8_t kLineMaxSpeedPercent = 60U;
const uint8_t kLineDefaultSpeedPercent = 35U;
}  // namespace config

// The numbers go out in the line message.
enum class LinePhase : uint8_t {
  kIdle = 0,
  kWait = 1,
  kSweepLeft = 2,
  kSweepRight = 3,
  kReturn = 4,       // back to the line after the sweep
  kFollow = 5,
  kSearchFirst = 6,  // towards the side the line was last seen on
  kSearchSecond = 7,
};

// How line tracking ended. The numbers go out in the finished message.
enum class LineResult : uint8_t {
  kNone = 0,
  kStopped = 1,      // a stop, the link timeout, the battery or another command
  kLost = 2,         // searched both ways, no line
  kNoContrast = 3,   // the sweep didn't see both floor and line
  kNoFloor = 4,      // all three sensors dark for too long
  kStuck = 5,        // asked to turn at full correction, and it didn't (S7)
  kNoGyro = 6,
  kTimedOut = 7,     // a sweep or a search took too long
};

bool lineSpeedValid(int16_t percent);

struct LineInput {
  uint32_t nowMs;
  bool driving;  // the safety supervisor is following a command
  uint16_t headingCdeg;
  int32_t rateCdps;  // positive counterclockwise
  SignalStatus gyro;
  LineReadings readings;
};

struct LineStep {
  bool drive;
  int8_t left;
  int8_t right;
  uint32_t commandMs;  // when the request was last refreshed, for S3
  bool stop;
  bool calibrated;     // set once, when the sweep gave a new calibration
  LineResult result;   // set once, in the frame it ends
};

class LineFollower {
 public:
  // From the computer: a new id starts, the running id refreshes (S3), and
  // the id that just ended is ignored, as for moves. The supervisor must
  // already be driving, which takes a deliberate neutral (S1).
  void request(uint8_t id, uint8_t speedPercent, uint32_t nowMs);
  // From the robot itself, such as key 1 on the remote: runs without a computer.
  void startLocal(uint8_t speedPercent, uint32_t nowMs);
  void cancel();
  LineStep update(const LineInput& input);

  bool active() const { return phase_ != LinePhase::kIdle; }
  LinePhase phase() const { return phase_; }
  uint8_t id() const { return id_; }  // 0 when started on the robot
  const LineCalibration& calibration() const { return sweep_.calibration(); }
  const LinePosition& position() const { return position_; }

 private:
  void start(uint8_t id, uint8_t speedPercent, uint32_t nowMs);
  void enter(LinePhase phase);
  void enterSpin(LinePhase phase, int8_t direction);
  LineStep end(LineResult result, bool stop);
  LineStep spin(const LineInput& input);
  LineStep follow(const LineInput& input);
  LineStep tracks(int32_t left, int32_t right) const;
  int32_t control(int32_t aimCdps, int32_t rateCdps, int32_t forward, int32_t limit);
  bool gyroUsable(SignalStatus status);

  LineSweep sweep_;
  LinePosition position_ = {LineSeen::kNone, 0, {0U, 0U, 0U}};
  LinePhase phase_ = LinePhase::kIdle;
  uint8_t id_ = 0U;
  uint8_t speed_ = 0U;
  bool local_ = false;
  bool cancelled_ = false;
  bool headingKnown_ = false;
  uint32_t startMs_ = 0U;
  uint32_t commandMs_ = 0U;
  uint16_t lastHeading_ = 0U;
  int32_t turned_ = 0;      // since the start, or since the line was lost
  int32_t powerSum_ = 0;    // the rate controller's integral
  int32_t aim_ = 0;         // turn rate asked for while following
  uint16_t frames_ = 0U;    // in this phase
  int8_t direction_ = 1;    // of a spin: 1 left, -1 right
  int8_t side_ = 1;         // where the line was last seen
  uint8_t noLineFrames_ = 0U;
  uint8_t allDarkFrames_ = 0U;
  uint8_t foundFrames_ = 0U;
  uint8_t searches_ = 0U;
  uint8_t stuckFrames_ = 0U;
  uint8_t substituteFrames_ = 0U;
};

}  // namespace oc

#endif  // OC_LINEFOLLOW_H
