/**
 * @file
 * The safety supervisor: the only code that decides what the motors do,
 * from commands, time and the battery. See docs/architecture.md, A2.
 */
#ifndef OC_SAFETY_H
#define OC_SAFETY_H

#include <stdint.h>

namespace oc {

namespace config {
/**
 * How long a drive command lasts without a new one, in ms (proposed).
 *
 * @req S3
 */
const uint32_t kLinkTimeoutMs = 300U;
/**
 * The most that heading hold may add to one track and take from the other,
 * in tenths of a percent of the allowed maximum. The supervisor limits it
 * itself, whatever it is asked for.
 */
const int16_t kMaxTrimPermille = 60;
}  // namespace config

/** What the supervisor is doing with the motors. */
enum class DriveState : uint8_t {
  kStandby = 0,  /**< Driver in standby since power-on, motors coast (S5). */
  kDriving = 1,  /**< Following the latest drive command. */
  kStopped = 2,  /**< Motors braked after a stop, timeout or low battery. */
};

/** What to send to the motor driver. */
struct MotorOutput {
  bool enabled;  /**< False keeps the driver in standby. */
  int16_t left;  /**< Left track PWM, -255 to 255. Negative is backward. */
  int16_t right; /**< Right track PWM, same range. */
};

/**
 * Decides what the motors do, from drive commands, stops, time and the battery.
 *
 * After power-on and after every stop, drive commands are ignored until a
 * neutral one (both sides 0) arrives. A stream of resent drive commands
 * therefore can't undo a stop: driving again takes a deliberate new command.
 */
class SafetySupervisor {
 public:
  /**
   * Asks the robot to drive. The supervisor decides if it does.
   *
   * @param[in] leftPercent   Left track, -100 to 100 % of the allowed maximum.
   *                          Negative is backward.
   * @param[in] rightPercent  Right track, same range.
   * @param[in] nowMs         Current time, in ms since power-on. It may wrap around.
   *
   * @return Nothing. The caller isn't told if the command is ignored.
   *
   * @pre After power-on or a stop, send a neutral command (0, 0) first, or
   *      this is ignored.
   * @pre Both sides are within -100 to 100: the supervisor doesn't clamp them.
   *
   * @req F4, S1, S3, S5
   */
  void drive(int8_t leftPercent, int8_t rightPercent, uint32_t nowMs);

  /**
   * Brakes, and holds the motors stopped until the next neutral command.
   * It also clears the trim. In standby, the motors keep coasting.
   *
   * @return Nothing.
   *
   * @req F4, S1
   */
  void stop();

  /**
   * Sets heading hold's small correction to the tracks.
   *
   * Positive adds to the right track and takes from the left, which turns
   * the robot left. It changes the output while driving and nothing else:
   * it isn't a command, so it doesn't refresh the link timeout (S3), arm the
   * supervisor or outlast a stop.
   *
   * @param[in] permille  Correction, in tenths of a percent of the allowed
   *                      maximum. Limited to config::kMaxTrimPermille either way.
   *
   * @return Nothing. The caller isn't told if the correction was limited.
   */
  void setTrim(int16_t permille);

  /**
   * Tells the supervisor whether the floor is gone, from the line sensors.
   *
   * While it is, a track asked to go forward stops the robot, and like any
   * stop it holds until a neutral command. Backward still works, to get away
   * from an edge: the sensors are at the front.
   *
   * @param[in] noFloor  True while the line sensors see no floor.
   *
   * @return Nothing.
   *
   * @req S8
   *
   * @timing Call once every frame, before update().
   */
  void setNoFloor(bool noFloor) { noFloor_ = noFloor; }

  /**
   * Whether the floor is gone, as last given to setNoFloor().
   *
   * @return True while there is no floor.
   *
   * @req S8
   */
  bool noFloor() const { return noFloor_; }

  /**
   * Applies the link timeout, the battery cutoff and the no-floor stop, and
   * works out the motor output.
   *
   * @param[in] nowMs         Current time, in ms since power-on. It may wrap around.
   * @param[in] pwmLimit      Highest PWM allowed, 0 to 255. Higher values count
   *                          as 255.
   * @param[in] driveAllowed  False while the battery is critical: driving stops.
   *
   * @return What to send to the motor driver. Each track is within
   *         -pwmLimit to pwmLimit.
   *
   * @req S3, S8, S9, S10
   *
   * @timing Call once every frame, 10 ms. The link timeout is checked only here.
   */
  MotorOutput update(uint32_t nowMs, uint16_t pwmLimit, bool driveAllowed);

  /**
   * What the supervisor is doing with the motors.
   *
   * @return The drive state.
   */
  DriveState state() const { return state_; }

  /**
   * Whether driving stopped because no drive command came in time.
   *
   * @return True from the timeout until the next accepted drive command.
   *
   * @req S3
   */
  bool linkTimedOut() const { return linkTimedOut_; }

  /**
   * The left track the latest accepted command asks for.
   *
   * @return -100 to 100 %. Zero when stopped or in standby.
   */
  int8_t commandedLeft() const { return leftPercent_; }

  /**
   * The right track the latest accepted command asks for.
   *
   * @return -100 to 100 %. Zero when stopped or in standby.
   */
  int8_t commandedRight() const { return rightPercent_; }

 private:
  DriveState state_ = DriveState::kStandby;
  int8_t leftPercent_ = 0;
  int8_t rightPercent_ = 0;
  uint32_t lastCommandMs_ = 0U;
  bool linkTimedOut_ = false;
  bool noFloor_ = false;
  int16_t trimPermille_ = 0;
  bool armed_ = false;  // true once a neutral command has followed the last stop
};

}  // namespace oc

#endif  // OC_SAFETY_H
