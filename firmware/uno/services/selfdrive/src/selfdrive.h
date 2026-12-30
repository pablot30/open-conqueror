// What the modes that drive by the ultrasonic distance share (F7, F8):
// starting and staying alive, the reasons to stop, the filtered distance and
// measured turns. A mode is a class built on SelfDrive that adds its phases.
//
// Like a move, a mode never sets the motors: it asks the safety supervisor.
#ifndef OC_SELFDRIVE_H
#define OC_SELFDRIVE_H

#include <stdint.h>

#include <diagnostics.h>
#include <motion.h>
#include <ultrasonic.h>

namespace oc {

namespace config {
// All proposed: tested only on the simulated robot in the unit tests.
const uint32_t kSelfDriveStartDelayMs = 1000U;  // stands still first (S6), hands off
const uint8_t kSelfDriveMinSpeedPercent = 20U;
const uint8_t kSelfDriveMaxSpeedPercent = 50U;
const uint8_t kSelfDriveDefaultSpeedPercent = 40U;  // about 15 cm/s on a hard floor (measured)
const int16_t kSelfDriveTurnDps = 60;
// Stands still this long before and after a turn, so the robot has stopped
// and old echoes have died away.
const uint8_t kSelfDriveSettleFrames = 20U;
// Three pings take 0.18 s. Without three echoes in this time after settling,
// the distance is unknown.
const uint8_t kSelfDriveMeasureFrames = 60U;
}  // namespace config

// The modes, numbered as their keys on the remote, for those that have one.
// The numbers go out in the mode's messages.
enum class ModeId : uint8_t {
  kAvoid = 2,
  kFollow = 3,
  kCheck = 4,  // the self-check (F20), which drives by the gyro instead
  kScan = 5,   // only from the computer (F21)
};

// How a mode ended. The numbers go out in the mode's finished message.
enum class ModeResult : uint8_t {
  kNone = 0,
  kStopped = 1,     // a stop, the link timeout, the battery or another command
  kNoFloor = 2,     // S8
  kNoDistance = 3,  // the ultrasonic gets no echoes at all
  kNoGyro = 4,
  kStuck = 5,       // S7: a turn that doesn't turn, or driving without getting closer
  kBoxedIn = 6,     // obstacles all round
  kLost = 7,        // searched both ways, nothing to follow
  kChecked = 8,     // the self-check finished; its report says how each part did
  kScanned = 9,     // the scan turned all the way round
};

bool modeRequestValid(int16_t mode, int16_t speedPercent);

struct ModeInput {
  uint32_t nowMs;
  bool driving;  // the safety supervisor is following a command
  bool noFloor;
  uint16_t headingCdeg;
  int32_t rateCdps;  // positive counterclockwise
  SignalStatus gyro;
  bool echo;  // a ping has been answered since the last frame
  uint16_t distanceMm;  // by that ping
  SignalStatus ranging;
};

struct ModeStep {
  bool drive;
  int8_t left;
  int8_t right;
  uint32_t commandMs;  // when the request was last refreshed, for S3
  bool stop;
  ModeResult result;   // set once, in the frame it ends
};

class SelfDrive {
 public:
  // From the computer: a new id starts, the running id refreshes (S3), and
  // the id that just ended is ignored, as for moves. The supervisor must
  // already be driving, which takes a deliberate neutral (S1).
  void request(uint8_t id, uint8_t speedPercent, uint32_t nowMs);
  // From a key on the remote: runs without a computer.
  void startLocal(uint8_t speedPercent, uint32_t nowMs);
  void cancel();

  bool active() const { return phase_ != kIdle; }
  uint8_t phase() const { return phase_; }
  uint8_t id() const { return id_; }  // 0 when started on the robot
  uint16_t distanceMm() const { return filter_.value(); }

 protected:
  // Phases 0 and 1 are the same in every mode. After waiting comes kFirst.
  static const uint8_t kIdle = 0U;
  static const uint8_t kWait = 1U;
  static const uint8_t kFirst = 2U;

  // The part of a frame that every mode starts with. False if there's nothing
  // left for the mode to do in this frame: step says what to return.
  bool begin(const ModeInput& input, ModeStep& step);
  // Its two halves, for a mode with its own rules about the floor and the gyro.
  // The first ends the run if it was cancelled or stopped (S1, S3, S5).
  bool allowed(const ModeInput& input, ModeStep& step);
  // The second keeps it alive, takes the distance and waits before kFirst.
  bool advance(const ModeInput& input, ModeStep& step);
  void enter(uint8_t phase);
  ModeStep end(ModeResult result);
  ModeStep tracks(int8_t left, int8_t right) const;
  // A phase that stands still, then turns by an angle, positive left. True
  // when it's done; otherwise step says what to return.
  bool turned(int16_t degrees, const ModeInput& input, ModeStep& step, int16_t dps = config::kSelfDriveTurnDps);
  // A phase that stands still, then takes a fresh distance. True when it's
  // done; mm is 0 if the distance is unknown, which must never pass for clear.
  bool measured(uint16_t& mm);

  MedianOfThree filter_;
  uint16_t frames_ = 0U;  // in this phase
  uint8_t speed_ = 0U;

 private:
  void start(uint8_t id, uint8_t speedPercent, uint32_t nowMs);

  Mover turner_;
  uint8_t turnId_ = 0U;
  uint8_t phase_ = kIdle;
  uint8_t id_ = 0U;
  bool local_ = false;
  bool cancelled_ = false;
  uint8_t substituteFrames_ = 0U;
  uint32_t startMs_ = 0U;
  uint32_t commandMs_ = 0U;
};

}  // namespace oc

#endif  // OC_SELFDRIVE_H
