#include <cmath>

#include "check.h"
#include "safety.h"
#include "selfcheck.h"

using oc::CheckPhase;
using oc::ModeResult;
using oc::SignalStatus;

namespace {

const uint8_t kLines = oc::kPartLineLeft | oc::kPartLineMiddle | oc::kPartLineRight;
const uint8_t kTracks = oc::kPartTrackLeft | oc::kPartTrackRight;

// A tank whose parts can each be broken. Its track and gyro behaviour is a
// guess; the line readings are like the ones measured on our robot.
struct Robot {
  oc::SelfCheck check;
  oc::SafetySupervisor safety;  // the real one, so the two are tested together
  // Percent below which a track doesn't move the robot, and which way it goes.
  double threshold[2] = {45.0, 45.0};
  double way[2] = {1.0, 1.0};
  SignalStatus gyro = SignalStatus::kValid;
  int noiseCdps = 8;       // the gyro's rate jumps by this much either way
  int driftCdps = 0;
  bool deaf = false;
  bool noFloor = false;
  bool driveAllowed = true;
  bool batteryOk = true;
  uint16_t line[3] = {420U, 400U, 440U};      // our wooden table
  uint16_t pulledUp[3] = {560U, 540U, 580U};
  double lineEndsAtDeg = 0.0;  // the middle sensor is on a dark line until turned this far

  double degrees = 0.0;
  double rate = 0.0;       // degrees a second
  double forward = 0.0;    // summed track power, for where it ends up
  double mostRight = 0.0;
  double mostLeft = 0.0;
  bool moved = false;
  bool resend = true;
  uint32_t nowMs = 5000U;
  ModeResult result = ModeResult::kNone;
  oc::MotorOutput motors = {false, 0, 0};
  int cameraMoves = 0;
  uint8_t pan = 0U;
  uint8_t tilt = 0U;
  uint8_t panMost = 90U;
  uint8_t tiltLeast = 90U;

  void start() {
    safety.drive(0, 0, nowMs);
    check.request(9U, 40U, nowMs);
  }
  void frame() {
    nowMs += 10U;
    oc::ModeInput input;
    input.nowMs = nowMs;
    input.driving = (safety.state() == oc::DriveState::kDriving);
    input.noFloor = noFloor;
    double wrapped = std::fmod(degrees, 360.0);
    wrapped += (wrapped < 0.0) ? 360.0 : 0.0;
    input.headingCdeg = static_cast<uint16_t>(static_cast<int>(wrapped * 100.0) % 36000);
    const int noise = ((nowMs / 10U) % 2U == 0U) ? noiseCdps : -noiseCdps;
    input.rateCdps = static_cast<int32_t>(rate * 100.0) + noise + driftCdps;
    input.gyro = gyro;
    input.echo = !deaf && ((nowMs % 60U) == 0U);
    input.distanceMm = 900U;
    input.ranging = deaf ? SignalStatus::kError : SignalStatus::kValid;
    oc::CheckInput parts;
    parts.driveAllowed = driveAllowed;
    parts.batteryOk = batteryOk;
    for (int i = 0; i < 3; ++i) {
      parts.lines.raw[i] = line[i];
      parts.pulledUp.raw[i] = pulledUp[i];
    }
    if (std::fabs(degrees) < lineEndsAtDeg) {
      parts.lines.raw[1] = 800U;
    }
    if (resend && ((nowMs % 100U) == 0U)) {
      check.request(9U, 40U, nowMs);
    }
    if (check.active()) {
      const oc::ModeStep step = check.update(input, parts);
      if (step.drive) {
        safety.drive(step.left, step.right, step.commandMs);
      }
      if (step.stop) {
        safety.stop();
      }
      if (step.result != ModeResult::kNone) {
        result = step.result;
      }
      if (check.camera(pan, tilt)) {
        ++cameraMoves;
        panMost = (pan > panMost) ? pan : panMost;
        tiltLeast = (tilt < tiltLeast) ? tilt : tiltLeast;
      }
    }
    safety.setNoFloor(noFloor);
    motors = safety.update(nowMs, 200U, driveAllowed);
    const double speed[2] = {track(0, motors.left), track(1, motors.right)};
    moved = moved || (motors.left != 0) || (motors.right != 0);
    CHECK((motors.left == 0) || (motors.right == 0));  // always one track by itself
    rate += ((speed[1] - speed[0]) - rate) * 0.12;
    degrees += rate * 0.01;
    forward += (speed[0] + speed[1]) * 0.01;
    mostLeft = std::fmax(mostLeft, degrees);
    mostRight = std::fmin(mostRight, degrees);
  }
  double track(int side, int16_t pwm) const {
    const double percent = pwm / 2.0;
    const double size = std::fabs(percent);
    const double speed = (size > threshold[side]) ? (size - threshold[side]) * 3.0 : 0.0;
    return way[side] * ((percent < 0.0) ? -speed : speed);
  }
  void run(double seconds = 30.0) {
    for (int i = 0; (i < static_cast<int>(seconds * 100.0)) && (result == ModeResult::kNone); ++i) {
      frame();
    }
  }
  bool runTo(CheckPhase phase) {
    for (int i = 0; (i < 3000) && (result == ModeResult::kNone); ++i) {
      frame();
      if (check.phase() == static_cast<uint8_t>(phase)) {
        return true;
      }
    }
    return false;
  }
  bool stopped() const { return (motors.left == 0) && (motors.right == 0); }
  bool reports(uint8_t failed, uint8_t untested) const {
    return (result == ModeResult::kChecked) && (check.failed() == failed) && (check.untested() == untested);
  }
};

void aHealthyRobotPassesEverything() {  // F20
  Robot robot;
  robot.start();
  robot.run();
  CHECK(robot.reports(0U, 0U));
  CHECK(robot.check.leftPercent() > 45U && robot.check.leftPercent() <= 100U);
  CHECK(robot.check.rightPercent() > 45U);
  // It turned both ways, and ended close to where it began.
  CHECK(robot.mostRight < -9.0 && robot.mostLeft > 9.0);
  CHECK(robot.mostRight > -40.0 && robot.mostLeft < 40.0);
  CHECK(std::fabs(robot.degrees) < 25.0);
  CHECK(robot.stopped() && robot.safety.state() == oc::DriveState::kStopped);
}

void movesTheCameraAndCentresIt() {  // F20, F14
  Robot robot;
  robot.start();
  CHECK(robot.runTo(CheckPhase::kLeftForward));
  CHECK(robot.cameraMoves == 5 && robot.panMost == 120U && robot.tiltLeast == 60U);
  CHECK(robot.pan == 90U && robot.tilt == 90U);
  CHECK(!robot.moved);  // the tracks stand still until here
}

void aBrokenGyroFailsAndLeavesTheTracksUntested() {  // F20
  Robot missing;
  missing.gyro = SignalStatus::kError;
  missing.start();
  missing.run();
  CHECK(missing.reports(oc::kPartGyro, kTracks) && !missing.moved);
  Robot frozen;
  frozen.noiseCdps = 0;
  frozen.start();
  frozen.run();
  CHECK(frozen.reports(oc::kPartGyro, kTracks) && !frozen.moved);
  Robot drifting;
  drifting.driftCdps = -400;
  drifting.start();
  drifting.run();
  CHECK(drifting.reports(oc::kPartGyro, kTracks) && !drifting.moved);
}

void aGyroLostWhileTurningStopsTheTracks() {  // F20
  Robot robot;
  robot.start();
  CHECK(robot.runTo(CheckPhase::kLeftForward));
  robot.gyro = SignalStatus::kError;
  robot.frame();
  CHECK(robot.reports(oc::kPartGyro, kTracks) && robot.stopped());
}

void noEchoesFailTheUltrasonicOnly() {  // F20
  Robot robot;
  robot.deaf = true;
  robot.start();
  robot.run();
  CHECK(robot.reports(oc::kPartUltrasonic, 0U));
}

void anUnpluggedLineSensorFails() {  // F20
  Robot robot;
  robot.line[2] = 400U;  // a floating input may copy its neighbour
  robot.pulledUp[2] = 1023U;
  robot.start();
  robot.run();
  CHECK(robot.reports(oc::kPartLineRight, 0U));
  Robot all;  // the whole board reads like a light floor, as on our robot
  for (int i = 0; i < 3; ++i) {
    all.line[i] = static_cast<uint16_t>(184U + (3U * static_cast<unsigned>(i)));
    all.pulledUp[i] = 1023U;
  }
  all.start();
  all.run();
  CHECK(all.reports(kLines, 0U));
}

void aLineSensorThatNeverSeesTheFloorFails() {  // F20
  Robot robot;
  robot.line[0] = 980U;
  robot.pulledUp[0] = 990U;
  robot.start();
  robot.run();
  CHECK(robot.reports(oc::kPartLineLeft, 0U));
}

void standingOnALineIsFine() {  // F20: turning takes the sensor off it
  Robot robot;
  robot.lineEndsAtDeg = 6.0;
  robot.start();
  robot.run();
  CHECK(robot.reports(0U, 0U));
}

void liftedItChecksTheRestWithoutDriving() {  // F20, S8
  Robot robot;
  robot.noFloor = true;
  for (int i = 0; i < 3; ++i) {
    robot.line[i] = 1017U;  // 30 cm up, measured on 2026-12-31
    robot.pulledUp[i] = 1020U;
  }
  robot.start();
  robot.run();
  CHECK(robot.reports(0U, kLines | kTracks) && !robot.moved);
}

void putDownHalfwayItsLineSensorsPass() {  // F20
  Robot robot;
  robot.noFloor = true;
  for (int i = 0; i < 3; ++i) {
    robot.line[i] = 1017U;
    robot.pulledUp[i] = 1020U;
  }
  robot.start();
  CHECK(robot.runTo(CheckPhase::kCamera));
  robot.noFloor = false;
  for (uint16_t& value : robot.line) {
    value = 420U;
  }
  robot.run();
  CHECK(robot.reports(0U, 0U));
}

void losingTheFloorWhileTurningStopsIt() {  // S8
  Robot robot;
  robot.start();
  CHECK(robot.runTo(CheckPhase::kRightForward));
  robot.run(0.6);
  CHECK(!robot.stopped());
  robot.noFloor = true;
  robot.frame();
  CHECK(robot.reports(0U, oc::kPartTrackRight) && robot.stopped());
}

void aTrackThatDoesNotTurnTheRobotFails() {  // F20, S7
  Robot robot;
  robot.threshold[0] = 200.0;
  robot.start();
  CHECK(robot.runTo(CheckPhase::kLeftForward));
  const uint32_t since = robot.nowMs;
  CHECK(robot.runTo(CheckPhase::kRightForward));  // goes on to the other one
  CHECK((robot.nowMs - since) <= 1750U);
  robot.run();
  CHECK(robot.reports(oc::kPartTrackLeft, 0U));
  CHECK(robot.check.leftPercent() == 0U && robot.check.rightPercent() > 0U);
}

void aTrackThatTurnsTheWrongWayFails() {  // F20
  Robot robot;
  robot.way[1] = -1.0;
  robot.start();
  robot.run();
  CHECK(robot.reports(oc::kPartTrackRight, 0U));
}

void theBattery() {  // F20, S9
  Robot low;
  low.batteryOk = false;
  low.start();
  low.run();
  CHECK(low.reports(oc::kPartBattery, 0U));
  Robot critical;  // the supervisor won't drive, and the report still comes
  critical.batteryOk = false;
  critical.driveAllowed = false;
  critical.start();
  critical.run(0.1);
  CHECK(critical.reports(oc::kPartBattery, static_cast<uint8_t>(~oc::kPartBattery)) && !critical.moved);
}

void aSecondRunStartsAfresh() {  // F20
  Robot robot;
  robot.deaf = true;
  robot.start();
  robot.run();
  CHECK(robot.check.failed() == oc::kPartUltrasonic);
  robot.deaf = false;
  robot.result = ModeResult::kNone;
  robot.resend = false;
  robot.safety.drive(0, 0, robot.nowMs);
  robot.check.startLocal(0U, robot.nowMs);  // from the remote, without a computer (F10)
  robot.run();
  CHECK(robot.reports(0U, 0U) && robot.check.id() == 0U);
}

void aStopHoldsInEveryPhase() {  // S1
  for (uint8_t phase = 1U; phase <= 7U; ++phase) {
    Robot robot;
    robot.start();
    CHECK(robot.runTo(static_cast<CheckPhase>(phase)));
    robot.run(0.3);
    robot.safety.stop();
    for (int i = 0; i < 100; ++i) {
      robot.frame();
      CHECK(robot.stopped());
    }
    CHECK(robot.result == ModeResult::kStopped && !robot.check.active());
  }
}

void neverStartsWithoutTheNeutral() {  // S1, S5
  Robot robot;
  robot.check.request(9U, 40U, robot.nowMs);
  robot.run();
  CHECK(robot.result == ModeResult::kStopped && !robot.moved);
}

void stopsWhenTheComputerGoesQuiet() {  // S3
  Robot robot;
  robot.start();
  CHECK(robot.runTo(CheckPhase::kLeftForward));
  robot.resend = false;
  robot.run(0.45);
  CHECK(robot.result == ModeResult::kStopped && robot.stopped());
}

}  // namespace

void runUnitTests() {
  aHealthyRobotPassesEverything();
  movesTheCameraAndCentresIt();
  aBrokenGyroFailsAndLeavesTheTracksUntested();
  aGyroLostWhileTurningStopsTheTracks();
  noEchoesFailTheUltrasonicOnly();
  anUnpluggedLineSensorFails();
  aLineSensorThatNeverSeesTheFloorFails();
  standingOnALineIsFine();
  liftedItChecksTheRestWithoutDriving();
  putDownHalfwayItsLineSensorsPass();
  losingTheFloorWhileTurningStopsIt();
  aTrackThatDoesNotTurnTheRobotFails();
  aTrackThatTurnsTheWrongWayFails();
  theBattery();
  aSecondRunStartsAfresh();
  aStopHoldsInEveryPhase();
  neverStartsWithoutTheNeutral();
  stopsWhenTheComputerGoesQuiet();
}
