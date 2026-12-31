#include <cmath>

#include "avoid.h"
#include "check.h"
#include "distance_world.h"

using oc::AvoidPhase;
using oc::ModeResult;

namespace {

typedef world::World<oc::Avoider> World;

bool runTo(World& world, AvoidPhase phase, double seconds = 30.0) {
  return world.runTo(static_cast<uint8_t>(phase), seconds);
}
bool drivesOn(World& world) {
  const bool there = runTo(world, AvoidPhase::kDrive);
  world.frame();
  return there && !world.stopped();
}
bool faces(const World& world, double degrees) { return std::fabs(world.degrees() - degrees) < 8.0; }

void waitsThenDrivesStraight() {  // F7, S6
  World world;
  world.start();
  for (int i = 0; i < 95; ++i) {
    world.frame();
    CHECK(world.stopped());  // standing still first
  }
  world.run(10.0);
  CHECK(world.result == ModeResult::kNone && world.x > 100.0 && std::fabs(world.y) < 1.0);
}

void stopsShortOfABoxAndLooksBothWays() {  // F7
  World world;
  world.box(100.0, 0.0, 10.0);  // its front is at 90 cm
  world.start();
  CHECK(runTo(world, AvoidPhase::kTurnLeft));
  CHECK(runTo(world, AvoidPhase::kLookLeft));
  CHECK(faces(world, 90.0));
  CHECK(world.nearestCm > 12.0 && world.nearestCm < 20.0);
  CHECK(runTo(world, AvoidPhase::kLookRight));
  CHECK(faces(world, -90.0));
  CHECK(drivesOn(world) && faces(world, -90.0));  // both clear: no need to turn again
  world.run(5.0);
  CHECK(world.result == ModeResult::kNone && world.y < -30.0);
}

void takesTheClearerSide() {  // F7: a corner, both ways round
  World left;
  left.walls.push_back({80.0, -300.0, 80.0, 300.0, false});
  left.walls.push_back({-300.0, -60.0, 300.0, -60.0, false});
  left.start();
  CHECK(runTo(left, AvoidPhase::kLookAhead));
  CHECK(faces(left, 90.0));
  left.run(3.0);
  CHECK(left.y > 15.0 && left.nearestCm > 8.0);
  World right;
  right.walls.push_back({80.0, -300.0, 80.0, 300.0, false});
  right.walls.push_back({-300.0, 60.0, 300.0, 60.0, false});
  right.start();
  CHECK(runTo(right, AvoidPhase::kLookRight));
  CHECK(drivesOn(right) && faces(right, -90.0));
}

void turnsBackInADeadEnd() {  // F7
  World world;
  world.walls.push_back({100.0, -25.0, 100.0, 25.0, false});
  world.walls.push_back({30.0, 25.0, 100.0, 25.0, false});
  world.walls.push_back({30.0, -25.0, 100.0, -25.0, false});
  world.start();
  CHECK(runTo(world, AvoidPhase::kTurnAway));
  CHECK(drivesOn(world) && faces(world, -180.0));
  world.run(6.0);
  CHECK(world.result == ModeResult::kNone && world.x < 40.0);
}

void givesUpWhenBoxedIn() {  // F7
  World world;
  world.box(0.0, 0.0, 26.0);
  world.start();
  world.run(60.0);
  CHECK(world.result == ModeResult::kBoxedIn && world.stopped());
}

void oneFalseReadingDoesNotStopIt() {  // F7: seen in the floor logs of 2026-11-20
  World world;
  world.falseEvery = 4;
  world.start();
  world.run(15.0);
  CHECK(world.result == ModeResult::kNone && world.x > 150.0);
}

void aSideWithoutEchoesIsNotClear() {  // F7: unknown, never clear
  World world;
  world.box(100.0, 0.0, 10.0);
  world.start();
  CHECK(runTo(world, AvoidPhase::kLookRight));
  world.deaf = true;
  CHECK(runTo(world, AvoidPhase::kTurnAway));  // left, which did answer
  world.deaf = false;
  CHECK(drivesOn(world) && faces(world, 90.0));
}

void stopsWithoutEchoes() {  // F7, T3
  World world;
  world.start();
  CHECK(drivesOn(world));
  world.run(2.0);
  world.deaf = true;
  world.run(0.4);
  CHECK(world.result == ModeResult::kNoDistance && world.stopped());
}

void stopsWithoutProgress() {  // S7
  World world;
  world.box(100.0, 0.0, 10.0);
  world.start();
  world.run(3.0);
  world.held = true;
  world.run(1.7);
  CHECK(world.result == ModeResult::kNone);
  world.run(0.8);
  CHECK(world.result == ModeResult::kStuck && world.stopped());
}

void stopsWhenATurnDoesNotTurn() {  // S7
  World world;
  world.box(60.0, 0.0, 10.0);
  world.start();
  CHECK(runTo(world, AvoidPhase::kTurnLeft));
  world.held = true;
  world.run(6.0);
  CHECK(world.result == ModeResult::kStuck && world.stopped());
}

void stopsWithoutAFloorOrAGyro() {  // S8, A5
  World edge;
  edge.start();
  edge.run(3.0);
  edge.noFloor = true;
  edge.frame();
  CHECK(edge.result == ModeResult::kNoFloor && edge.stopped());
  World gyro;
  gyro.start();
  gyro.run(3.0);
  gyro.gyro = oc::SignalStatus::kSubstitute;
  gyro.run(0.2);
  CHECK(gyro.result == ModeResult::kNone);
  gyro.run(0.02);
  CHECK(gyro.result == ModeResult::kNoGyro && gyro.stopped());
}

void stopsWhenTheComputerGoesQuiet() {  // S3
  World world;
  world.start();
  world.run(3.0);
  CHECK(!world.stopped());
  world.resend = false;
  world.run(0.4);
  CHECK(world.result == ModeResult::kStopped && world.stopped());
  world.resend = true;  // late resends don't start it again (S1)
  for (int i = 0; i < 100; ++i) {
    world.frame();
    CHECK(world.stopped() && !world.mode.active());
  }
}

void aStopHoldsInEveryPhase() {  // S1
  for (uint8_t phase = 1U; phase <= 8U; ++phase) {
    World world;
    world.walls.push_back({80.0, -300.0, 80.0, 300.0, false});
    world.walls.push_back({-300.0, -60.0, 300.0, -60.0, false});
    world.start();
    CHECK(world.runTo(phase));
    world.safety.stop();
    for (int i = 0; i < 50; ++i) {
      world.frame();
      CHECK(world.stopped());
    }
    CHECK(world.result == ModeResult::kStopped);
  }
}

void runsWithoutAComputerFromTheRemote() {  // F10
  World world;
  world.resend = false;
  world.safety.drive(0, 0, world.nowMs);
  world.mode.startLocal(40U, world.nowMs);
  world.run(5.0);
  CHECK(world.result == ModeResult::kNone && !world.stopped() && world.mode.id() == 0U);
  world.mode.cancel();  // an arrow key takes over
  world.run(0.1);
  CHECK(world.result == ModeResult::kStopped);
}

void onlyValidRequests() {  // F7
  CHECK(oc::modeRequestValid(2, 20) && oc::modeRequestValid(2, 50) && oc::modeRequestValid(3, 40) &&
        oc::modeRequestValid(4, 40));
  CHECK(!oc::modeRequestValid(2, 19) && !oc::modeRequestValid(2, 51));
  CHECK(!oc::modeRequestValid(1, 40) && !oc::modeRequestValid(5, 40));
}

}  // namespace

void runUnitTests() {
  waitsThenDrivesStraight();
  stopsShortOfABoxAndLooksBothWays();
  takesTheClearerSide();
  turnsBackInADeadEnd();
  givesUpWhenBoxedIn();
  oneFalseReadingDoesNotStopIt();
  aSideWithoutEchoesIsNotClear();
  stopsWithoutEchoes();
  stopsWithoutProgress();
  stopsWhenATurnDoesNotTurn();
  stopsWithoutAFloorOrAGyro();
  stopsWhenTheComputerGoesQuiet();
  aStopHoldsInEveryPhase();
  runsWithoutAComputerFromTheRemote();
  onlyValidRequests();
}
