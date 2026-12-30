#include <cmath>

#include "check.h"
#include "distance_world.h"
#include "follow.h"

using oc::FollowPhase;
using oc::ModeResult;

namespace {

typedef world::World<oc::Follower> World;

bool runTo(World& world, FollowPhase phase, double seconds = 30.0) {
  return world.runTo(static_cast<uint8_t>(phase), seconds);
}
// A box 20 cm wide whose near side is this far from the sensor, ahead.
void place(World& world, double cm) {
  world.walls.clear();
  world.box(world.sensorX() + cm + 10.0, world.sensorY(), 10.0);
}
void placeAt(World& world, double cm, double degrees) {
  world.walls.clear();
  world.box((cm + 10.0) * std::cos(degrees * world::kDeg), (cm + 10.0) * std::sin(degrees * world::kDeg), 10.0);
}
// Moves the box away along x for some time, unevenly, as a hand does.
void lead(World& world, double cms, double seconds) {
  for (int i = 0; (i < static_cast<int>(seconds * 100.0)) && (world.result == ModeResult::kNone); ++i) {
    for (world::Wall& wall : world.walls) {
      const double now = cms * (1.0 + (0.4 * std::sin(world.nowMs * 0.002)));
      wall.ax += now * 0.01;
      wall.bx += now * 0.01;
    }
    world.frame();
  }
}

void approachesAndStopsAtItsDistance() {  // F8, S6
  const double thresholds[][2] = {{25.0, 1.0}, {5.0, 0.43}, {30.0, 1.5}};  // tracks that don't match the guess
  for (const auto& tracks : thresholds) {
    World world;
    world.threshold = tracks[0];
    world.cmsPerPercent = tracks[1];
    place(world, 50.0);
    world.start();
    for (int i = 0; i < 95; ++i) {
      world.frame();
      CHECK(world.stopped());  // standing still first
    }
    world.run(10.0);
    CHECK(world.result == ModeResult::kNone && world.stopped());
    CHECK(world.nearestCm > 16.0 && world.ping() < 24.5);
  }
}

void slowsDownSmoothly() {  // F8
  World world;
  place(world, 50.0);
  world.start();
  CHECK(runTo(world, FollowPhase::kFollow));
  int16_t last = 200;
  bool moved = false;
  for (int i = 0; i < 800; ++i) {
    world.frame();
    if (world.motors.left > 0) {
      moved = true;
      CHECK(world.motors.left <= (last + 2));  // only ever slower on the way in
      last = world.motors.left;
    }
  }
  CHECK(moved && last < 65 && world.stopped());
}

void followsAMovingBox() {  // F8
  World world;
  place(world, 25.0);
  world.start();
  world.run(3.0);
  lead(world, 10.0, 10.0);
  CHECK(world.result == ModeResult::kNone && world.x > 80.0);
  CHECK(world.ping() > 22.0 && world.ping() < 32.0);  // it lags by speed over gain, about 7 cm
  lead(world, 0.0, 3.0);  // the box stops suddenly
  CHECK(world.stopped() && world.nearestCm > 16.0);
}

void doesNotBackAway() {  // F8
  World world;
  place(world, 25.0);
  world.start();
  world.run(3.0);
  place(world, 8.0);
  for (int i = 0; i < 300; ++i) {
    world.frame();
    CHECK(world.motors.left >= 0 && world.motors.right >= 0);
  }
  CHECK(world.result == ModeResult::kNone && world.stopped());
}

void searchesBothWaysThenStops() {  // F8
  World world;
  place(world, 25.0);
  world.start();
  world.run(3.0);
  world.walls.clear();  // the box is taken away
  world.run(30.0);
  CHECK(world.result == ModeResult::kLost && world.stopped());
  CHECK(world.mostTurned > 86.0 && world.mostTurned < 100.0);
  CHECK(world.leastTurned < -86.0 && world.leastTurned > -100.0);
}

void findsTheBoxOnEitherSide() {  // F8
  const double sides[] = {60.0, -60.0, 35.0, -35.0};
  for (double degrees : sides) {
    World world;
    world.start();
    placeAt(world, 45.0, degrees);
    CHECK(runTo(world, FollowPhase::kLook));
    CHECK(std::fabs(world.degrees() - degrees) < 15.0);
    world.run(6.0);
    CHECK(world.result == ModeResult::kNone && world.stopped() && world.ping() < 24.5);
  }
}

void searchesPastSomethingWithoutEchoes() {  // F8
  World world;
  world.start();
  CHECK(runTo(world, FollowPhase::kSearchLeft));
  world.deaf = true;
  world.run(1.0);
  CHECK(world.result == ModeResult::kNone);
  world.deaf = false;
  placeAt(world, 45.0, 85.0);
  CHECK(runTo(world, FollowPhase::kLook));
}

void searchesAgainOnlyAfterFollowing() {  // F8: no endless searching
  World world;
  place(world, 25.0);
  world.start();
  world.run(3.0);
  world.walls.clear();
  CHECK(runTo(world, FollowPhase::kSearchLeft));
  placeAt(world, 45.0, 60.0);
  CHECK(runTo(world, FollowPhase::kLook));
  world.walls.clear();  // gone again before it settled
  world.run(3.0);
  CHECK(world.result == ModeResult::kLost);
}

void ignoresOneFalseReading() {  // F8: seen in the floor logs of 2026-11-20
  World world;
  world.falseEvery = 4;
  place(world, 50.0);
  world.start();
  world.run(8.0);
  CHECK(world.result == ModeResult::kNone && world.ping() < 24.5);
}

void stopsWithoutEchoesFloorOrProgress() {  // S7, S8, T3
  World deaf;
  place(deaf, 50.0);
  deaf.start();
  deaf.run(1.5);
  deaf.deaf = true;
  deaf.run(0.4);
  CHECK(deaf.result == ModeResult::kNoDistance && deaf.stopped());
  World edge;
  place(edge, 50.0);
  edge.start();
  edge.run(1.5);
  edge.noFloor = true;
  edge.frame();
  CHECK(edge.result == ModeResult::kNoFloor && edge.stopped());
  World held;
  place(held, 40.0);
  held.held = true;
  held.start();
  held.run(10.5);
  CHECK(held.result == ModeResult::kNone);
  held.run(1.0);
  CHECK(held.result == ModeResult::kStuck && held.stopped());
}

void stopsWhenTheComputerGoesQuiet() {  // S3
  World world;
  place(world, 55.0);
  world.start();
  world.run(1.5);
  CHECK(!world.stopped());
  world.resend = false;
  world.run(0.4);
  CHECK(world.result == ModeResult::kStopped && world.stopped());
}

void aStopHoldsInEveryPhase() {  // S1
  for (uint8_t phase = 1U; phase <= 6U; ++phase) {
    World world;
    world.start();
    placeAt(world, 45.0, (phase == 4U) ? 200.0 : 60.0);
    if (phase != 4U) {
      world.start();
    }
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
  place(world, 50.0);
  world.safety.drive(0, 0, world.nowMs);
  world.mode.startLocal(40U, world.nowMs);
  world.run(8.0);
  CHECK(world.result == ModeResult::kNone && world.x > 20.0 && world.mode.id() == 0U);
}

}  // namespace

void runUnitTests() {
  approachesAndStopsAtItsDistance();
  slowsDownSmoothly();
  followsAMovingBox();
  doesNotBackAway();
  searchesBothWaysThenStops();
  findsTheBoxOnEitherSide();
  searchesPastSomethingWithoutEchoes();
  searchesAgainOnlyAfterFollowing();
  ignoresOneFalseReading();
  stopsWithoutEchoesFloorOrProgress();
  stopsWhenTheComputerGoesQuiet();
  aStopHoldsInEveryPhase();
  runsWithoutAComputerFromTheRemote();
}
