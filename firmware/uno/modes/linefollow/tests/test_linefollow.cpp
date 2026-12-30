#include <cmath>
#include <cstdlib>

#include "check.h"
#include "linefollow.h"
#include "safety.h"

using oc::LineFollower;
using oc::LineInput;
using oc::LinePhase;
using oc::LineResult;
using oc::LineStep;
using oc::SignalStatus;

namespace {

const double kPi = 3.14159265358979;

// Where the robot drives. Distances in centimetres. lineDistance() is how
// far a point is from the middle of the line.
struct Track {
  enum Kind { kOval, kCorner, kLineEnds, kBlank, kLifted };
  Kind kind = kOval;
  double floorRaw = 200.0;
  double lineRaw = 800.0;
  // The mat that came with the robot: line width measured by the maintainer,
  // curve radius and straights estimated from a photo (2026-12-29).
  double width = 2.1;
  double radius = 19.0;
  double straight = 37.0;

  double lineDistance(double x, double y) const {
    switch (kind) {
      case kOval: {  // starts on the lower straight, driving towards +x
        const double half = straight / 2.0;
        const double along = std::fmax(-half, std::fmin(half, x));
        return std::fabs(std::hypot(x - along, y - radius) - radius);
      }
      case kCorner:  // along +x to 30 cm, then a square left turn
        return std::fmin(segment(x, y, -20.0, 0.0, 30.0, 0.0), segment(x, y, 30.0, 0.0, 30.0, 60.0));
      case kLineEnds:
        return segment(x, y, -20.0, 0.0, 30.0, 0.0);
      default:
        return 1000.0;
    }
  }
  static double segment(double x, double y, double ax, double ay, double bx, double by) {
    const double length2 = ((bx - ax) * (bx - ax)) + ((by - ay) * (by - ay));
    double t = (((x - ax) * (bx - ax)) + ((y - ay) * (by - ay))) / length2;
    t = std::fmax(0.0, std::fmin(1.0, t));
    return std::hypot(x - (ax + (t * (bx - ax))), y - (ay + (t * (by - ay))));
  }
};

// A tank with skidding tracks: a track does nothing below a threshold of
// power, both follow with a lag, and turning takes more than the tracks'
// spacing says. Every number is a guess to be replaced by robot logs.
struct Tank {
  double x = 0.0;
  double y = 0.0;
  double headingRad = 0.0;
  double leftCms = 0.0;
  double rightCms = 0.0;
  double threshold = 25.0;     // percent
  double cmsPerPercent = 1.0;  // 40% gives about 15 cm/s, as measured on our floor
  double turnWidthCm = 30.0;
  double leftGain = 1.0;       // tracks that don't match
  double sensorsAheadCm = 6.2;
  bool held = false;

  double track(int8_t percent) const {
    const double size = std::fabs(static_cast<double>(percent));
    const double speed = (size > threshold) ? (size - threshold) * cmsPerPercent : 0.0;
    return (percent < 0) ? -speed : speed;
  }
  double rateRad() const { return held ? 0.0 : (rightCms - leftCms) / turnWidthCm; }
  void step(int8_t left, int8_t right) {  // one frame, 10 ms
    leftCms += ((track(left) * leftGain) - leftCms) * 0.12;
    rightCms += (track(right) - rightCms) * 0.12;
    headingRad += rateRad() * 0.01;
    const double speed = held ? 0.0 : (leftCms + rightCms) / 2.0;
    x += speed * std::cos(headingRad) * 0.01;
    y += speed * std::sin(headingRad) * 0.01;
  }
  double sensorX(double side) const {
    return x + (sensorsAheadCm * std::cos(headingRad)) - (side * std::sin(headingRad));
  }
  double sensorY(double side) const {
    return y + (sensorsAheadCm * std::sin(headingRad)) + (side * std::cos(headingRad));
  }
};

struct World {
  Track track;
  Tank tank;
  LineFollower mode;
  oc::SafetySupervisor safety;  // the real one, so the two are tested together
  uint32_t nowMs = 5000U;
  bool resend = true;           // the computer keeps the run alive
  SignalStatus gyro = SignalStatus::kValid;
  LineResult result = LineResult::kNone;
  oc::MotorOutput motors = {false, 0, 0};
  int calibrations = 0;
  int searches = 0;
  double worstCm = 0.0;         // of the middle sensor, once following
  double mostTurnedRad = 0.0;
  double leastTurnedRad = 0.0;
  LinePhase before = LinePhase::kIdle;

  oc::LineReadings read() const {
    oc::LineReadings readings;
    for (int i = 0; i < 3; ++i) {
      const double side = 1.3 * (1 - i);
      double raw = 965.0;
      if (track.kind != Track::kLifted) {
        const double away = track.lineDistance(tank.sensorX(side), tank.sensorY(side));
        const double dark = 1.0 / (1.0 + std::exp((away - (track.width / 2.0)) / 0.12));
        raw = track.floorRaw + (dark * (track.lineRaw - track.floorRaw));
        raw += static_cast<double>((std::rand() % 17) - 8);  // noise
      }
      if (i == 2) {
        raw -= 100.0;  // our robot's right sensor reads low
      }
      readings.raw[i] = static_cast<uint16_t>(std::fmax(0.0, raw));
    }
    return readings;
  }

  LineStep frame() {
    nowMs += 10U;
    if (resend) {
      mode.request(9U, 35U, nowMs);
    }
    double degrees = std::fmod(tank.headingRad * 180.0 / kPi, 360.0);
    if (degrees < 0.0) {
      degrees += 360.0;
    }
    const LineInput input = {nowMs, safety.state() == oc::DriveState::kDriving,
                             static_cast<uint16_t>(static_cast<int>(degrees * 100.0) % 36000),
                             static_cast<int32_t>(tank.rateRad() * 18000.0 / kPi), gyro, read()};
    const LineStep step = mode.update(input);
    if (step.drive) {
      safety.drive(step.left, step.right, step.commandMs);
    }
    if (step.stop) {
      safety.stop();
    }
    if (step.calibrated) {
      ++calibrations;
    }
    if (step.result != LineResult::kNone) {
      result = step.result;
    }
    motors = safety.update(nowMs, 200U, true);
    tank.step(static_cast<int8_t>(motors.left / 2), static_cast<int8_t>(motors.right / 2));
    if ((mode.phase() == LinePhase::kSearchFirst) && (before != LinePhase::kSearchFirst)) {
      ++searches;
    }
    before = mode.phase();
    mostTurnedRad = std::fmax(mostTurnedRad, tank.headingRad);
    leastTurnedRad = std::fmin(leastTurnedRad, tank.headingRad);
    if ((mode.phase() == LinePhase::kFollow) && (nowMs > 14000U)) {
      worstCm = std::fmax(worstCm, track.lineDistance(tank.sensorX(0.0), tank.sensorY(0.0)));
    }
    return step;
  }

  void start() {
    safety.drive(0, 0, nowMs);  // the computer's neutral
    mode.request(9U, 35U, nowMs);
  }
  void run(double seconds) {
    for (int i = 0; (i < static_cast<int>(seconds * 100.0)) && (result == LineResult::kNone); ++i) {
      frame();
    }
  }
  bool runTo(LinePhase phase) {
    for (int i = 0; i < 3000; ++i) {
      frame();
      if (mode.phase() == phase) {
        return true;
      }
    }
    return false;
  }
  bool stopped() const { return (motors.left == 0) && (motors.right == 0); }
};

void followsTheOval(World& world, double limitCm = 0.6) {
  world.start();
  world.run(80.0);
  CHECK(world.result == LineResult::kNone && world.mode.phase() == LinePhase::kFollow);
  CHECK(world.calibrations == 1 && world.searches == 0);
  CHECK(world.tank.headingRad > 4.0 * kPi);  // two laps of the oval, to the left
  CHECK(world.worstCm < limitCm);
}

void followsTheMatOnDifferentFloors() {  // F6: without changing any setting
  const double floors[][2] = {{200.0, 800.0}, {470.0, 900.0}, {150.0, 400.0}};  // paper, our table, a faint line
  for (const auto& floor : floors) {
    World world;
    world.track.floorRaw = floor[0];
    world.track.lineRaw = floor[1];
    followsTheOval(world);
  }
}

void followsWhenTheRobotIsNotAsGuessed() {  // F6: geometry and tracks are estimates
  const double ahead[] = {4.5, 7.5};
  for (double cm : ahead) {
    World world;
    world.tank.sensorsAheadCm = cm;
    followsTheOval(world);
  }
  World narrow;
  narrow.tank.turnWidthCm = 20.0;
  followsTheOval(narrow);
  // Tracks that skid hard: a stopped inner track alone can't take the mat's
  // curves, so the line drifts to an outer sensor, but it is never lost.
  World wide;
  wide.tank.turnWidthCm = 50.0;
  followsTheOval(wide, 1.6);
  World uneven;
  uneven.tank.leftGain = 0.85;
  followsTheOval(uneven);
}

void waitsThenSweepsBothWays() {  // F6, S6
  World world;
  world.start();
  for (int i = 0; i < 95; ++i) {
    world.frame();
    CHECK(world.stopped());  // standing still first
  }
  CHECK(world.runTo(LinePhase::kFollow));
  CHECK(world.mostTurnedRad > (59.0 * kPi / 180.0) && world.mostTurnedRad < (80.0 * kPi / 180.0));
  CHECK(world.leastTurnedRad < (-59.0 * kPi / 180.0) && world.leastTurnedRad > (-80.0 * kPi / 180.0));
  const oc::LineCalibration& c = world.mode.calibration();
  CHECK(oc::lineCalibrationValid(c));
  CHECK(c.floor[2] < c.floor[0] && c.line[2] < c.line[0]);  // T5: the low sensor kept its own
}

void refusesAFloorWithoutALine() {  // F6
  World blank;
  blank.track.kind = Track::kBlank;
  blank.start();
  blank.run(30.0);
  CHECK(blank.result == LineResult::kNoContrast && blank.stopped() && blank.calibrations == 0);
}

void takesASquareCornerBySearching() {  // F6
  World world;
  world.track.kind = Track::kCorner;
  world.start();
  world.run(11.0);
  CHECK(world.result == LineResult::kNone && world.mode.phase() == LinePhase::kFollow);
  CHECK(world.tank.y > 10.0 && world.tank.headingRad > 1.2 && world.tank.headingRad < 1.9);
}

void searchesBothWaysThenStops() {  // F6: the line ends
  World world;
  world.track.kind = Track::kLineEnds;
  world.start();
  CHECK(world.runTo(LinePhase::kFollow));
  CHECK(world.runTo(LinePhase::kSearchFirst));
  world.mostTurnedRad = world.tank.headingRad;
  world.leastTurnedRad = world.tank.headingRad;
  const double lostAt = world.tank.headingRad;
  world.run(30.0);
  CHECK(world.result == LineResult::kLost && world.stopped());
  const double hundred = 100.0 * kPi / 180.0;
  CHECK((world.mostTurnedRad - lostAt) > (hundred - 0.05) && (lostAt - world.leastTurnedRad) > (hundred - 0.05));
}

void stopsWhenLifted() {  // S8, in this mode
  World world;
  world.start();
  CHECK(world.runTo(LinePhase::kFollow));
  world.run(3.0);
  world.track.kind = Track::kLifted;
  world.run(0.5);
  CHECK(world.result == LineResult::kNoFloor && world.stopped());
}

void crossesALineAcrossTheTrack() {  // all dark for the time a 2 cm line takes
  World world;
  world.start();
  CHECK(world.runTo(LinePhase::kFollow));
  world.run(3.0);
  world.track.kind = Track::kLifted;
  world.run(0.2);
  world.track.kind = Track::kOval;
  world.run(5.0);
  CHECK(world.result == LineResult::kNone && world.mode.phase() == LinePhase::kFollow);
}

void stopsWhenTheComputerGoesQuiet() {  // S3
  World world;
  world.start();
  CHECK(world.runTo(LinePhase::kFollow));
  world.resend = false;
  world.run(0.29);
  CHECK(!world.stopped());
  world.run(0.05);
  CHECK(world.result == LineResult::kStopped && world.stopped());
  world.resend = true;  // the link comes back with late resends: it stays stopped (S1)
  for (int i = 0; i < 100; ++i) {
    world.frame();
    CHECK(world.stopped());
  }
}

void runsWithoutAComputerWhenStartedOnTheRobot() {  // F10
  World world;
  world.resend = false;
  world.safety.drive(0, 0, world.nowMs);
  world.mode.startLocal(oc::config::kLineDefaultSpeedPercent, world.nowMs);
  world.run(20.0);
  CHECK(world.result == LineResult::kNone && world.mode.phase() == LinePhase::kFollow);
  world.safety.stop();  // MODE, OK or {S}
  world.run(0.1);
  CHECK(world.result == LineResult::kStopped && world.stopped());
}

void aStopHoldsInEveryPhase() {  // S1
  const LinePhase phases[] = {LinePhase::kWait, LinePhase::kSweepLeft, LinePhase::kReturn, LinePhase::kFollow};
  for (LinePhase phase : phases) {
    World world;
    world.start();
    CHECK(world.runTo(phase));
    world.safety.stop();
    for (int i = 0; i < 100; ++i) {
      world.frame();
      CHECK(world.stopped());
    }
    CHECK(world.result == LineResult::kStopped);
  }
}

void cannotStartWithoutANeutral() {  // S1, S5
  World world;
  world.mode.request(9U, 35U, world.nowMs);
  world.run(3.0);
  CHECK(world.result == LineResult::kStopped && world.stopped());
}

void needsTheGyro() {  // A5
  World world;
  world.start();
  CHECK(world.runTo(LinePhase::kFollow));
  world.gyro = SignalStatus::kSubstitute;
  world.run(0.1);
  CHECK(world.result == LineResult::kNone);
  world.gyro = SignalStatus::kError;
  world.run(0.1);
  CHECK(world.result == LineResult::kNoGyro && world.stopped());
}

void aHeldRobotStops() {  // S7
  World world;
  world.tank.held = true;
  world.start();
  world.run(10.0);
  CHECK(world.result == LineResult::kStuck && world.stopped());
}

void anotherCommandTakesOver() {
  World world;
  world.start();
  CHECK(world.runTo(LinePhase::kFollow));
  world.resend = false;
  world.mode.cancel();
  const LineStep step = world.frame();
  CHECK(step.result == LineResult::kStopped && !step.stop && !step.drive);
}

void rejectsBadRequests() {
  LineFollower mode;
  mode.request(0U, 35U, 0U);
  mode.request(1U, 5U, 0U);
  mode.request(1U, 90U, 0U);
  mode.startLocal(90U, 0U);
  CHECK(!mode.active());
}

void aRobotHeldInACurveStops() {  // S7: not only while it looks for the line
  World world;
  world.start();
  CHECK(world.runTo(LinePhase::kFollow));
  while ((world.tank.headingRad < 1.0) && (world.nowMs < 60000U)) {
    world.frame();
  }
  CHECK(world.mode.phase() == LinePhase::kFollow);
  world.tank.held = true;
  world.run(10.0);  // 8.3 s today: gentle curves build up power slowly
  CHECK(world.result == LineResult::kStuck && world.stopped());
}

void aSpinThatNeverArrivesStops() {  // S1, F6: a gyro whose heading stands still
  LineFollower mode;
  oc::SafetySupervisor safety;
  uint32_t nowMs = 0U;
  safety.drive(0, 0, nowMs);
  mode.startLocal(35U, nowMs);
  LineResult result = LineResult::kNone;
  while ((result == LineResult::kNone) && (nowMs < 30000U)) {
    nowMs += 10U;
    const LineStep step = mode.update({nowMs, safety.state() == oc::DriveState::kDriving, 0U,
                                       oc::config::kLineSpinRateCdps, SignalStatus::kValid, {{200U, 800U, 200U}}});
    if (step.drive) {
      safety.drive(step.left, step.right, step.commandMs);
    }
    if (step.stop) {
      safety.stop();
    }
    result = step.result;
  }
  CHECK(result == LineResult::kTimedOut);
  CHECK(nowMs < 12000U);  // 1 s of waiting and 10 s of turning
  CHECK(safety.state() == oc::DriveState::kStopped);
}

// Takes the line away whenever the robot follows it, and gives it back while
// it searches. Returns how many searches it took to give up.
int searchesUntilItGivesUp(World& world) {
  world.searches = 0;
  for (int i = 0; (i < 6000) && (world.result == LineResult::kNone); ++i) {
    world.track.kind = (world.mode.phase() == LinePhase::kFollow) ? Track::kBlank : Track::kOval;
    world.frame();
  }
  CHECK(world.result == LineResult::kLost && world.stopped());
  world.track.kind = Track::kOval;
  return world.searches;
}

void doesNotSearchForever() {  // S1, F6: a line it finds and loses again and again
  World world;
  world.start();
  CHECK(world.runTo(LinePhase::kFollow));
  CHECK(searchesUntilItGivesUp(world) == oc::config::kLineMaxSearches);
}

void aSecondRunForgetsTheFirst() {  // S6, F6
  World world;
  world.start();
  CHECK(world.runTo(LinePhase::kFollow));
  CHECK(searchesUntilItGivesUp(world) == oc::config::kLineMaxSearches);

  // Put back on the line, on a lighter table, turned another way.
  world.tank = Tank();
  world.tank.headingRad = 0.1;
  world.track.floorRaw = 470.0;
  world.track.lineRaw = 900.0;
  world.result = LineResult::kNone;
  world.mode.cancel();  // the neutral that comes before every run lets its id start again
  world.start();
  for (int i = 0; i < 95; ++i) {
    world.frame();
    CHECK(world.stopped());  // it stands still first again
  }
  CHECK(world.runTo(LinePhase::kFollow));
  CHECK(world.calibrations == 2);
  CHECK(world.mode.calibration().floor[0] > 400U);  // learned on this floor
  CHECK(searchesUntilItGivesUp(world) == oc::config::kLineMaxSearches);
}

void severalCrossingsAreNotNoFloor() {  // S8, in this mode: short dark spells don't add up
  World world;
  world.start();
  CHECK(world.runTo(LinePhase::kFollow));
  world.run(3.0);
  for (int i = 0; i < 4; ++i) {
    world.track.kind = Track::kLifted;
    world.run(0.15);
    world.track.kind = Track::kOval;
    world.run(1.0);
  }
  CHECK(world.result == LineResult::kNone && world.mode.phase() == LinePhase::kFollow);
}

void missedGyroReadsNowAndThenDontAddUp() {  // A5
  World world;
  world.start();
  CHECK(world.runTo(LinePhase::kFollow));
  for (int i = 0; i < 3 * oc::config::kLineSubstituteFrames; ++i) {  // every other read fails
    world.gyro = (i % 2 == 0) ? SignalStatus::kSubstitute : SignalStatus::kValid;
    world.frame();
  }
  CHECK(world.result == LineResult::kNone);
}

void aRunFromTheComputerExpiresEvenAfterOneFromTheRemote() {  // S3, F10
  World world;
  world.resend = false;
  world.safety.drive(0, 0, world.nowMs);
  world.mode.startLocal(oc::config::kLineDefaultSpeedPercent, world.nowMs);
  world.run(2.0);
  world.safety.stop();
  world.run(0.1);
  CHECK(world.result == LineResult::kStopped);
  world.result = LineResult::kNone;
  world.start();  // now the computer starts one, and goes quiet at once
  world.run(0.29);
  CHECK(world.result == LineResult::kNone);
  world.run(0.05);
  CHECK(world.result == LineResult::kStopped && world.stopped());
}

void aGyroThatStaysOnItsSubstituteStopsTheRun() {  // A5
  World world;
  world.start();
  CHECK(world.runTo(LinePhase::kFollow));
  world.gyro = SignalStatus::kSubstitute;
  world.run(0.25);  // it lasts 0.2 s
  CHECK(world.result == LineResult::kNoGyro && world.stopped());
}

}  // namespace

void runUnitTests() {
  followsTheMatOnDifferentFloors();
  followsWhenTheRobotIsNotAsGuessed();
  waitsThenSweepsBothWays();
  refusesAFloorWithoutALine();
  takesASquareCornerBySearching();
  searchesBothWaysThenStops();
  stopsWhenLifted();
  crossesALineAcrossTheTrack();
  stopsWhenTheComputerGoesQuiet();
  runsWithoutAComputerWhenStartedOnTheRobot();
  aStopHoldsInEveryPhase();
  cannotStartWithoutANeutral();
  needsTheGyro();
  aHeldRobotStops();
  anotherCommandTakesOver();
  rejectsBadRequests();
  aRobotHeldInACurveStops();
  aSpinThatNeverArrivesStops();
  doesNotSearchForever();
  aSecondRunForgetsTheFirst();
  severalCrossingsAreNotNoFloor();
  missedGyroReadsNowAndThenDontAddUp();
  aRunFromTheComputerExpiresEvenAfterOneFromTheRemote();
  aGyroThatStaysOnItsSubstituteStopsTheRun();
}
