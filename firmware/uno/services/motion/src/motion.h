// Motion: heading hold (F1, T4) and moves (F19). When both tracks are commanded equal, the
// robot should drive straight, so this holds the heading it had when the
// command started with a small PI controller on the gyro's heading, and
// asks for a small left/right correction. It never sets the motors: the
// correction goes to the safety supervisor as a trim, which limits it again.
// See docs/architecture.md, A2 (Motion) and A5 (signal status).
//
// The gyro is used only while its signal is valid, and briefly while it is a
// substitute (a missed read or two). Otherwise the robot drives without
// correction, and says so.
#ifndef OC_MOTION_H
#define OC_MOTION_H

#include <stdint.h>

#include <diagnostics.h>

namespace oc {

namespace config {
// Heading hold only works on a straight run at or above this speed. Below
// it the tracks hardly turn and a correction would be most of the command.
const int8_t kHoldMinSpeedPercent = 15;
// The correction never exceeds this, in tenths of a percent of the allowed
// maximum, added to one track and taken from the other ("a few percent").
const int16_t kHoldMaxCorrectionPermille = 50;
// Proportional gain: permille of correction for each degree of error. A
// first guess to be tuned on the floor.
const int16_t kHoldKpPermillePerDeg = 10;
// Integral gain: permille for each degree of error held for one second. It
// removes the steady drift of tracks that don't match. Also a first guess.
const int16_t kHoldKiPermillePerDegSec = 10;
// While the gyro is a substitute, keep the last correction for this many
// frames (200 ms), then drive without correction.
const uint8_t kHoldSubstituteFrames = 20U;
}  // namespace config

// What heading hold is doing. The numbers go out in the sensor message.
enum class HoldState : uint8_t {
  kOff = 0,         // not a straight run, so there's nothing to hold
  kHolding = 1,     // correcting from a valid gyro
  kSubstitute = 2,  // the gyro missed a read: the last correction, briefly
  kNoGyro = 3,      // a straight run, but the gyro can't be used: no correction
};

struct HoldInput {
  bool driving;           // the safety supervisor is following a command
  int8_t left;            // the commanded tracks, percent
  int8_t right;
  uint16_t headingCdeg;   // 0 to 35999, positive counterclockwise
  SignalStatus gyro;      // the heading's signal status
};

struct HoldOutput {
  int16_t correctionPermille;  // positive turns the robot left (counterclockwise)
  HoldState state;
};

class HeadingHold {
 public:
  // Call once per frame (100 times a second).
  HoldOutput update(const HoldInput& input);

  HoldState state() const { return state_; }
  int16_t correctionPermille() const { return correction_; }

 private:
  void reset();

  HoldState state_ = HoldState::kOff;
  bool captured_ = false;
  uint16_t target_ = 0U;
  int32_t integral_ = 0;   // error in hundredths of a degree, summed over frames
  int16_t correction_ = 0;
  uint8_t substituteFrames_ = 0U;
  int8_t direction_ = 0;   // 1 forward, -1 backward: a reversal starts a new hold
};

// ---------------------------------------------------------------------------
// Moves (F19): turn on the spot by an angle, or drive straight for a time.
// A turn controls its turn rate with the gyro, so it raises the power on a
// surface where the tracks skid hard, such as carpet, and reports "stuck" if
// even full power doesn't turn it (S7, #70). Like heading hold, a mover never
// sets the motors: it asks the safety supervisor, which can refuse or stop.

namespace config {
// The turn rate a turn aims for slows down as it nears its target: this
// many degrees a second for each degree still to go, but not below the
// minimum, so it doesn't creep. Proposed; to be tuned on the robot.
const int32_t kTurnSlowdownPerSecond = 3;
const int32_t kTurnMinRateCdps = 1500;   // 15 degrees a second
// A turn ends when it is this close to its target: 2 degrees.
const int32_t kTurnToleranceCdeg = 200;
// Power, in tenths of a percent of the allowed maximum. A turn starts at the
// IR remote's 40%, which turns the robot on a table.
const int32_t kTurnStartPermille = 400;
const int32_t kTurnMaxPermille = 1000;
// Rate controller: the output is the integral plus the rate error divided by
// kTurnKpDivisor. The integral grows by the error divided by kTurnKiDivisor
// each frame. Errors are in hundredths of a degree a second. First guesses.
const int32_t kTurnKpDivisor = 30;
const int32_t kTurnKiDivisor = 2000;
// Stuck: the power is at its maximum but the robot turns at less than a
// quarter of the rate it aims for, for a second (S7).
const uint8_t kTurnStuckFrames = 100U;
const int32_t kTurnStuckFraction = 4;
// No turn takes longer than 10 s.
const uint16_t kTurnMaxFrames = 1000U;
// The limits a move request must meet. Durations are in tenths of a second.
const int16_t kTurnMaxDeg = 720;
const uint8_t kTurnMinDps = 10U;
const uint8_t kTurnMaxDps = 180U;
const uint8_t kStraightMaxDs = 100U;
}  // namespace config

enum class MoveKind : uint8_t {
  kNone = 0,      // no request yet; zero, so that a Mover starts as all zeros and takes no flash
  kTurn = 1,      // value: degrees, positive left (counterclockwise); speed: degrees a second
  kStraight = 2,  // value: tenths of a second; speed: percent, negative backward
};

// How a move ended. The numbers go out in the move message.
enum class MoveResult : uint8_t {
  kNone = 0,      // still running, or nothing to report
  kDone = 1,      // reached its angle or ran its time
  kStuck = 2,     // a turn didn't turn, even at full power (S7)
  kStopped = 3,   // the supervisor stopped it, or another command took over
  kNoGyro = 4,    // a turn needs the gyro, and it isn't usable
  kTimedOut = 5,  // a turn took longer than kTurnMaxFrames
};

struct MoveRequest {
  uint8_t id;     // 1 to 255. The same id again refreshes the move (S3)
  MoveKind kind;
  int16_t value;
  int16_t speed;
};

// True if the request is within the limits above.
bool moveRequestValid(const MoveRequest& request);

struct MoveInput {
  uint32_t nowMs;
  bool driving;         // the safety supervisor is following a command
  uint16_t headingCdeg;
  int32_t rateCdps;     // positive counterclockwise
  SignalStatus gyro;
};

struct MoveStep {
  bool drive;           // ask the supervisor to drive these tracks
  int8_t left;
  int8_t right;
  uint32_t commandMs;   // when the request was last refreshed, for S3
  bool stop;            // ask the supervisor to stop: the move ended
  MoveResult result;    // set once, in the frame the move ends
};

class Mover {
 public:
  // A request with a new id starts a move, replacing any running one. The
  // same id as the running move refreshes it, so the link timeout (S3) runs
  // from the last refresh. The same id as a finished move is ignored, so a
  // late resend can't start it again, until another command comes.
  void request(const MoveRequest& request, uint32_t nowMs);
  // Another command took over: a running move ends as kStopped, without a
  // stop. With no move running, the finished move's id is forgotten, so a
  // computer that reconnects can't pick an id that the robot ignores.
  void cancel();
  // Call once per frame, after the gyro and before the supervisor.
  MoveStep update(const MoveInput& input);

  bool active() const { return active_; }
  uint8_t id() const { return request_.id; }
  // How far the robot has turned since the move started, positive left.
  int32_t turnedCdeg() const { return turned_; }

 private:
  MoveStep end(MoveResult result, bool stop);
  MoveStep turn(const MoveInput& input);

  MoveRequest request_ = {0U, MoveKind::kNone, 0, 0};
  bool active_ = false;
  bool cancelled_ = false;
  bool started_ = false;     // the first drive request has gone out
  uint32_t startMs_ = 0U;
  uint32_t refreshMs_ = 0U;
  uint16_t lastHeading_ = 0U;
  int32_t turned_ = 0;
  int32_t powerSum_ = 0;     // the turn controller's integral, permille × kTurnKiDivisor
  uint16_t frames_ = 0U;
  uint8_t stuckFrames_ = 0U;
  uint8_t substituteFrames_ = 0U;
  bool headingKnown_ = false;
};

// The smallest signed difference between two headings, in hundredths of a
// degree: 'to' minus 'from', from -18000 to 17999.
int32_t headingError(uint16_t to, uint16_t from);

}  // namespace oc

#endif  // OC_MOTION_H
