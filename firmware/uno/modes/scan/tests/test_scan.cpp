#include <cmath>
#include <vector>

#include "check.h"
#include "distance_world.h"
#include "scan.h"

using oc::ModeResult;
using oc::ScanPhase;

namespace {

typedef world::World<oc::Scanner> World;

struct Reading {
  double angle;  // degrees
  double cm;     // 0: no echo
};

// Runs it to the end, taking a reading every 0.1 s, as uno.ino does.
std::vector<Reading> scan(World& world, double seconds = 40.0) {
  std::vector<Reading> readings;
  for (int i = 1; (i < static_cast<int>(seconds * 100.0)) && (world.result == ModeResult::kNone); ++i) {
    world.frame();
    if (((i % 10) == 0) && (world.mode.phase() >= static_cast<uint8_t>(ScanPhase::kFirstHalf))) {
      readings.push_back({static_cast<double>(world.mode.angleDeg()), world.mode.readingMm() / 10.0});
      world.mode.reported();
    }
  }
  return readings;
}

Reading nearestBetween(const std::vector<Reading>& readings, double from, double to) {
  Reading nearest = {0.0, 1000.0};
  for (const Reading& r : readings) {
    if ((r.angle >= from) && (r.angle <= to) && (r.cm > 0.0) && (r.cm < nearest.cm)) {
      nearest = r;
    }
  }
  return nearest;
}

void turnsOnceToTheLeftOnTheSpot() {  // F21, S6
  World world;
  world.start();
  for (int i = 0; i < 95; ++i) {
    world.frame();
    CHECK(world.stopped());  // standing still first
  }
  const std::vector<Reading> readings = scan(world);
  CHECK(world.result == ModeResult::kScanned && !world.mode.active());
  CHECK(world.degrees() > 350.0 && world.degrees() < 370.0);
  CHECK(world.leastTurned > -1.0);
  CHECK(std::hypot(world.x, world.y) < 1.0);
  CHECK(world.stopped() && world.safety.state() == oc::DriveState::kStopped);
  // The angles it reports are the real ones, and leave no gaps.
  CHECK(readings.size() > 100U && std::fabs(readings.back().angle - world.degrees()) < 5.0);
  for (size_t i = 1U; i < readings.size(); ++i) {
    CHECK(std::fabs(readings[i].angle - readings[i - 1U].angle) < 8.0);
  }
}

void seesBoxesWhereTheyAre() {  // F21
  World world;
  world.box(0.0, 60.0, 10.0);     // to the left: 42 cm from the sensor when it faces it
  world.box(-100.0, 0.0, 10.0);   // behind: 82 cm
  world.box(0.0, -150.0, 10.0);   // to the right: 132 cm
  world.start();
  const std::vector<Reading> readings = scan(world);
  CHECK(world.result == ModeResult::kScanned);
  const double expected[][2] = {{90.0, 42.0}, {180.0, 82.0}, {270.0, 132.0}};
  for (const auto& box : expected) {
    const Reading nearest = nearestBetween(readings, box[0] - 45.0, box[0] + 45.0);
    CHECK(std::fabs(nearest.cm - box[1]) < 2.0);
    CHECK(std::fabs(nearest.angle - box[0]) < 20.0);  // the beam is about 30 wide
  }
  CHECK(nearestBetween(readings, 20.0, 40.0).cm > 399.0);  // nothing there
}

void aDistanceIsReportedOnceAndAMissAsNone() {  // F21: an old distance at a new angle would draw a wall that isn't there
  World world;
  world.box(100.0, 0.0, 10.0);
  world.start();
  CHECK(world.runTo(static_cast<uint8_t>(ScanPhase::kFirstHalf)));
  world.run(0.1);
  CHECK(world.mode.readingMm() > 0U);
  world.mode.reported();
  world.deaf = true;
  const std::vector<Reading> readings = scan(world);
  CHECK(world.result == ModeResult::kScanned);  // what gives no echo doesn't end it
  for (const Reading& r : readings) {
    CHECK(r.cm == 0.0);
  }
  CHECK(!readings.empty() && readings.back().angle > 350.0);  // the angle still counts
}

void aSecondScanStartsFromZero() {  // F21
  World world;
  world.start();
  scan(world);
  world.result = ModeResult::kNone;
  world.resend = false;
  world.safety.drive(0, 0, world.nowMs);
  world.mode.startLocal(40U, world.nowMs);
  const std::vector<Reading> readings = scan(world);
  CHECK(world.result == ModeResult::kScanned);
  CHECK(!readings.empty() && std::fabs(readings.front().angle) < 2.0 && readings.back().angle < 370.0);
}

void endsWhenItCannotGoOn() {  // S1, S3, S7, S8, F1
  const uint8_t phases[] = {static_cast<uint8_t>(ScanPhase::kFirstHalf), static_cast<uint8_t>(ScanPhase::kSecondHalf)};
  for (uint8_t phase : phases) {
    for (int what = 0; what < 5; ++what) {
      World world;
      world.start();
      CHECK(world.runTo(phase));
      world.run(1.0);
      CHECK(!world.stopped());
      ModeResult expected = ModeResult::kStopped;
      double within = 0.1;
      switch (what) {
        case 0:
          world.safety.stop();
          break;
        case 1:
          world.resend = false;  // the computer goes quiet
          within = 0.45;
          break;
        case 2:
          world.noFloor = true;
          expected = ModeResult::kNoFloor;
          break;
        case 3:
          world.gyro = oc::SignalStatus::kError;
          expected = ModeResult::kNoGyro;
          break;
        default:
          world.held = true;
          expected = ModeResult::kStuck;
          within = 11.0;
          break;
      }
      world.run(within);
      CHECK(world.result == expected && world.stopped());
    }
  }
}

}  // namespace

void runUnitTests() {
  turnsOnceToTheLeftOnTheSpot();
  seesBoxesWhereTheyAre();
  aDistanceIsReportedOnceAndAMissAsNone();
  aSecondScanStartsFromZero();
  endsWhenItCannotGoOn();
}
