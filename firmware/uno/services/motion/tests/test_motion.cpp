#include "check.h"
#include "motion.h"
#include "safety.h"

using oc::HeadingHold;
using oc::HoldInput;
using oc::HoldOutput;
using oc::HoldState;
using oc::MoveInput;
using oc::MoveKind;
using oc::MoveRequest;
using oc::MoveResult;
using oc::MoveStep;
using oc::Mover;
using oc::SignalStatus;

namespace {

// A simple robot: it turns at a rate that depends on the difference between
// its tracks, plus a steady drift from tracks that don't match. The gyro
// reads its heading exactly. Heading is in hundredths of a degree and
// counterclockwise is positive.
struct SimRobot {
  double headingCdeg = 0.0;
  double driftDps = 0.0;            // degrees per second, positive turns left
  double dpsPerPermille = 0.15;     // of correction, which adds to one track and takes from the other
  uint16_t reading() const {
    double h = headingCdeg;
    while (h < 0.0) {
      h += 36000.0;
    }
    while (h >= 36000.0) {
      h -= 36000.0;
    }
    return static_cast<uint16_t>(h);
  }
  void step(int16_t correctionPermille) {  // one frame, 10 ms
    const double dps = driftDps + (dpsPerPermille * 2.0 * correctionPermille);
    headingCdeg += dps * 100.0 * 0.01;
  }
};

HoldInput straight(const SimRobot& robot, SignalStatus gyro = SignalStatus::kValid) {
  return {true, 40, 40, robot.reading(), gyro};
}

// Runs a straight run of this many seconds and returns the largest heading
// error seen after the first two seconds.
double run(HeadingHold& hold, SimRobot& robot, double seconds, double& maxCorrection) {
  const uint16_t start = robot.reading();
  double worst = 0.0;
  maxCorrection = 0.0;
  for (int frame = 0; frame < static_cast<int>(seconds * 100.0); ++frame) {
    const HoldOutput out = hold.update(straight(robot));
    robot.step(out.correctionPermille);
    const double error = static_cast<double>(oc::headingError(robot.reading(), start)) / 100.0;
    if (frame > 200 && (error > worst || -error > worst)) {
      worst = (error > 0.0) ? error : -error;
    }
    const double c = (out.correctionPermille > 0) ? out.correctionPermille : -out.correctionPermille;
    if (c > maxCorrection) {
      maxCorrection = c;
    }
  }
  return worst;
}

void headingErrorTakesTheShortWay() {
  CHECK(oc::headingError(100U, 35900U) == 200);
  CHECK(oc::headingError(35900U, 100U) == -200);
  CHECK(oc::headingError(9000U, 0U) == 9000);
  CHECK(oc::headingError(0U, 9000U) == -9000);
  CHECK(oc::headingError(18000U, 0U) == -18000);
}

void holdsStraightDespiteDrift() {  // F1, T4
  const double drifts[] = {0.5, -0.5, 3.0, -3.0, 8.0};  // 0.5 degrees/s is T4
  for (double drift : drifts) {
    HeadingHold hold;
    SimRobot robot;
    robot.driftDps = drift;
    double maxCorrection = 0.0;
    const double worst = run(hold, robot, 20.0, maxCorrection);
    CHECK(worst < 1.0);                   // within a degree after settling
    CHECK(maxCorrection <= 50.0);          // a few percent at most
  }
}

void withoutHoldTheSameRobotDrifts() {  // the control for the test above
  SimRobot robot;
  robot.driftDps = 3.0;
  for (int frame = 0; frame < 2000; ++frame) {
    robot.step(0);
  }
  CHECK(robot.headingCdeg > 5000.0);  // 60 degrees in 20 s
}

void correctsAcrossTheWrapAround() {
  HeadingHold hold;
  SimRobot robot;
  robot.headingCdeg = 35950.0;  // just before north
  robot.driftDps = 4.0;
  double maxCorrection = 0.0;
  CHECK(run(hold, robot, 15.0, maxCorrection) < 1.0);
}

void signChecks() {  // drifting left needs a right turn, which is a negative correction
  HeadingHold hold;
  hold.update({true, 40, 40, 1000U, SignalStatus::kValid});  // captures 10 degrees
  HoldOutput out = hold.update({true, 40, 40, 1300U, SignalStatus::kValid});  // 3 degrees to the left
  CHECK(out.correctionPermille < 0);
  hold = HeadingHold();
  hold.update({true, 40, 40, 1000U, SignalStatus::kValid});
  out = hold.update({true, 40, 40, 700U, SignalStatus::kValid});
  CHECK(out.correctionPermille > 0);
}

void correctionIsLimited() {
  HeadingHold hold;
  hold.update({true, 40, 40, 0U, SignalStatus::kValid});
  HoldOutput out = hold.update({true, 40, 40, 9000U, SignalStatus::kValid});  // 90 degrees off
  CHECK(out.correctionPermille == -oc::config::kHoldMaxCorrectionPermille);
  for (int i = 0; i < 10000; ++i) {  // and the integral can't wind up past it
    out = hold.update({true, 40, 40, 9000U, SignalStatus::kValid});
  }
  CHECK(out.correctionPermille == -oc::config::kHoldMaxCorrectionPermille);
  out = hold.update({true, 40, 40, 0U, SignalStatus::kValid});  // back on target
  for (int i = 0; i < 500; ++i) {
    out = hold.update({true, 40, 40, 0U, SignalStatus::kValid});
  }
  CHECK(out.correctionPermille > -oc::config::kHoldMaxCorrectionPermille);  // it unwinds
}

void onlyForStraightRuns() {  // F1
  HeadingHold hold;
  CHECK(hold.update({true, 40, 40, 0U, SignalStatus::kValid}).state == HoldState::kHolding);
  CHECK(hold.update({true, 40, 20, 100U, SignalStatus::kValid}).state == HoldState::kOff);  // an arc
  CHECK(hold.update({true, -40, 40, 100U, SignalStatus::kValid}).state == HoldState::kOff);  // a spin
  CHECK(hold.update({true, 5, 5, 100U, SignalStatus::kValid}).state == HoldState::kOff);     // too slow
  CHECK(hold.update({false, 40, 40, 100U, SignalStatus::kValid}).state == HoldState::kOff);  // not driving
  CHECK(hold.update({true, 0, 0, 100U, SignalStatus::kValid}).correctionPermille == 0);
}

void capturesTheHeadingAtTheStartOfEachRun() {
  HeadingHold hold;
  hold.update({true, 40, 40, 5000U, SignalStatus::kValid});
  CHECK(hold.update({true, 40, 40, 5000U, SignalStatus::kValid}).correctionPermille == 0);
  hold.update({false, 0, 0, 5000U, SignalStatus::kValid});  // stopped
  // The robot was turned by hand, then driven again: the new run holds 9000.
  hold.update({true, 40, 40, 9000U, SignalStatus::kValid});
  CHECK(hold.update({true, 40, 40, 9000U, SignalStatus::kValid}).correctionPermille == 0);
  // Changing speed on a straight run keeps the same hold.
  hold.update({true, 40, 40, 9300U, SignalStatus::kValid});
  const HoldOutput faster = hold.update({true, 60, 60, 9300U, SignalStatus::kValid});
  CHECK(faster.correctionPermille != 0);
  // Forward to backward is a new command, with a new heading to hold.
  hold.update({true, -40, -40, 9300U, SignalStatus::kValid});
  CHECK(hold.update({true, -40, -40, 9300U, SignalStatus::kValid}).correctionPermille == 0);
}

void usesTheGyroOnlyWhileItIsValid() {  // A5
  HeadingHold hold;
  hold.update({true, 40, 40, 1000U, SignalStatus::kValid});
  const HoldOutput corrected = hold.update({true, 40, 40, 1300U, SignalStatus::kValid});
  CHECK(corrected.correctionPermille != 0 && corrected.state == HoldState::kHolding);

  // init, error and not available: no correction at all, and say so.
  const SignalStatus bad[] = {SignalStatus::kInit, SignalStatus::kError, SignalStatus::kNotAvailable};
  for (SignalStatus status : bad) {
    HeadingHold h;
    h.update({true, 40, 40, 1000U, SignalStatus::kValid});
    h.update({true, 40, 40, 1300U, SignalStatus::kValid});
    const HoldOutput out = h.update({true, 40, 40, 1300U, status});
    CHECK(out.correctionPermille == 0 && out.state == HoldState::kNoGyro);
  }
  // A run that starts with the gyro init drives without correction.
  HeadingHold start;
  CHECK(start.update({true, 40, 40, 0U, SignalStatus::kInit}).state == HoldState::kNoGyro);
  CHECK(start.update({true, 40, 40, 500U, SignalStatus::kInit}).correctionPermille == 0);
  // And holds the heading it has when the gyro becomes valid.
  start.update({true, 40, 40, 700U, SignalStatus::kValid});
  CHECK(start.update({true, 40, 40, 700U, SignalStatus::kValid}).correctionPermille == 0);
}

void aSubstituteKeepsTheLastCorrectionBrieflyThenGivesUp() {  // A5
  HeadingHold hold;
  hold.update({true, 40, 40, 1000U, SignalStatus::kValid});
  const HoldOutput last = hold.update({true, 40, 40, 1300U, SignalStatus::kValid});
  CHECK(last.correctionPermille != 0);
  HoldOutput out = last;
  for (uint8_t i = 0U; i < oc::config::kHoldSubstituteFrames; ++i) {
    out = hold.update({true, 40, 40, 1300U, SignalStatus::kSubstitute});
    CHECK(out.state == HoldState::kSubstitute && out.correctionPermille == last.correctionPermille);
  }
  out = hold.update({true, 40, 40, 1300U, SignalStatus::kSubstitute});  // too long
  CHECK(out.state == HoldState::kNoGyro && out.correctionPermille == 0);
  // Back to valid: hold where it is now, from a clean start.
  out = hold.update({true, 40, 40, 2000U, SignalStatus::kValid});
  CHECK(out.state == HoldState::kHolding && out.correctionPermille == 0);
}

void aShortSubstituteResumesTheSameHold() {
  HeadingHold hold;
  hold.update({true, 40, 40, 1000U, SignalStatus::kValid});
  hold.update({true, 40, 40, 1300U, SignalStatus::kValid});
  hold.update({true, 40, 40, 1300U, SignalStatus::kSubstitute});
  hold.update({true, 40, 40, 1300U, SignalStatus::kSubstitute});
  const HoldOutput out = hold.update({true, 40, 40, 1300U, SignalStatus::kValid});
  CHECK(out.state == HoldState::kHolding && out.correctionPermille < 0);  // still holding 1000
}

void asubstituteBeforeAnyCaptureGivesNothing() {
  HeadingHold hold;
  CHECK(hold.update({true, 40, 40, 0U, SignalStatus::kSubstitute}).state == HoldState::kNoGyro);
}

// ---------------------------------------------------------------------------
// Moves (F19). A robot that turns on the spot: the turn rate follows the
// track difference above a threshold, which is what skidding tracks need,
// with a short lag. A table needs little power; a carpet needs much more.
struct TurnSim {
  TurnSim(double threshold, double gain) : thresholdPercent(threshold), dpsPerPercent(gain) {}
  double thresholdPercent;  // below this the tracks don't turn the robot
  double dpsPerPercent;     // above it, degrees a second per percent
  bool held = false;        // someone holds the robot: it doesn't turn
  double headingCdeg = 0.0;
  double rateDps = 0.0;
  uint16_t reading() const {
    double h = headingCdeg;
    while (h < 0.0) {
      h += 36000.0;
    }
    while (h >= 36000.0) {
      h -= 36000.0;
    }
    return static_cast<uint16_t>(h);
  }
  void step(int8_t left, int8_t right) {  // one frame, 10 ms
    const double turn = (static_cast<double>(right) - static_cast<double>(left)) / 2.0;  // positive turns left
    const double size = (turn < 0.0) ? -turn : turn;
    double target = (size > thresholdPercent) ? (size - thresholdPercent) * dpsPerPercent : 0.0;
    if (turn < 0.0) {
      target = -target;
    }
    if (held) {
      target = 0.0;
    }
    rateDps += (target - rateDps) * 0.2;
    headingCdeg += rateDps * 100.0 * 0.01;
  }
};

const TurnSim kTable(15.0, 4.0);   // 40% turns it at 100 degrees a second
const TurnSim kCarpet(55.0, 3.0);  // 40% doesn't turn it at all

MoveInput sense(const TurnSim& sim, uint32_t nowMs, SignalStatus gyro = SignalStatus::kValid) {
  return {nowMs, true, sim.reading(), static_cast<int32_t>(sim.rateDps * 100.0), gyro};
}

struct TurnRun {
  MoveResult result = MoveResult::kNone;
  bool stopped = false;   // the last step asked for a stop
  int frames = 0;
  int strongest = 0;      // the most power asked for, percent
  double turnedDeg = 0.0; // after the robot has coasted to rest
};

TurnRun runMove(Mover& mover, TurnSim& sim, const MoveRequest& request, uint32_t& nowMs) {
  TurnRun run;
  const double start = sim.headingCdeg;
  mover.request(request, nowMs);
  for (; run.frames < 3000; ++run.frames) {
    nowMs += 10U;
    mover.request(request, nowMs);  // the computer resends it, as S3 wants
    const MoveStep step = mover.update(sense(sim, nowMs));
    if (step.drive) {
      const int power = (step.right > step.left) ? step.right : step.left;
      if (power > run.strongest) {
        run.strongest = power;
      }
      sim.step(step.left, step.right);
    } else {
      sim.step(0, 0);
    }
    if (step.result != MoveResult::kNone) {
      run.result = step.result;
      run.stopped = step.stop;
      break;
    }
  }
  for (int i = 0; i < 100; ++i) {  // braked: let it settle
    sim.step(0, 0);
  }
  run.turnedDeg = (sim.headingCdeg - start) / 100.0;
  return run;
}

MoveRequest turnBy(uint8_t id, int16_t degrees, int16_t dps = 90) { return {id, MoveKind::kTurn, degrees, dps}; }

void turnsByAngleOnAnySurface() {  // F19: within 5 degrees, on a table and on a carpet
  const TurnSim surfaces[] = {kTable, kCarpet};
  const int16_t angles[] = {90, -90, 360, -360, 30, 720};
  for (const TurnSim& surface : surfaces) {
    uint8_t id = 1U;
    for (int16_t angle : angles) {
      Mover mover;
      TurnSim sim = surface;
      uint32_t nowMs = 0U;
      const TurnRun run = runMove(mover, sim, turnBy(id, angle), nowMs);
      ++id;
      CHECK(run.result == MoveResult::kDone && run.stopped);
      const double miss = run.turnedDeg - angle;
      CHECK(miss < 5.0 && miss > -5.0);
    }
  }
}

void raisesThePowerWhereTheTracksSkidHard() {  // F19, #70: the remote's fixed 40% can't turn on carpet
  uint32_t nowMs = 0U;
  Mover onTable;
  TurnSim table = kTable;
  const TurnRun easy = runMove(onTable, table, turnBy(1U, 90), nowMs);
  Mover onCarpet;
  TurnSim carpet = kCarpet;
  const TurnRun hard = runMove(onCarpet, carpet, turnBy(1U, 90), nowMs);
  CHECK(easy.result == MoveResult::kDone && hard.result == MoveResult::kDone);
  CHECK(hard.strongest > 55 && hard.strongest > easy.strongest);
  CHECK(hard.frames < 300);  // 90 degrees in under 3 s
}

void aHeldRobotReportsStuckAndStops() {  // S7, F19
  Mover mover;
  TurnSim sim = kCarpet;
  sim.held = true;
  uint32_t nowMs = 0U;
  const TurnRun run = runMove(mover, sim, turnBy(1U, 90), nowMs);
  CHECK(run.result == MoveResult::kStuck && run.stopped);
  CHECK(run.strongest == 100);   // it tried full power first
  CHECK(run.frames < 400);       // and gave up within 4 s
  CHECK(!mover.active());
}

void aTurnThatNeverGetsThereTimesOut() {  // F19: slow but turning, so not stuck
  Mover mover;
  TurnSim sim(99.0, 6.0);  // full power turns it at 6 degrees a second, above a quarter of 20
  uint32_t nowMs = 0U;
  const TurnRun run = runMove(mover, sim, turnBy(1U, 360, 20), nowMs);
  CHECK(run.result == MoveResult::kTimedOut && run.stopped);
  CHECK(run.frames <= static_cast<int>(oc::config::kTurnMaxFrames) + 1);
}

void aTurnNeedsTheGyro() {  // F19, A5
  const SignalStatus bad[] = {SignalStatus::kInit, SignalStatus::kError, SignalStatus::kNotAvailable};
  for (SignalStatus status : bad) {
    Mover mover;
    mover.request(turnBy(1U, 90), 0U);
    const MoveStep step = mover.update(sense(kTable, 10U, status));
    CHECK(!step.drive && step.stop && step.result == MoveResult::kNoGyro);
  }
  // A missed read or two is fine; a long run of them isn't.
  Mover mover;
  mover.request(turnBy(1U, 90), 0U);
  MoveStep step = mover.update(sense(kTable, 10U));
  for (uint8_t i = 0U; i < oc::config::kHoldSubstituteFrames; ++i) {
    step = mover.update(sense(kTable, 20U, SignalStatus::kSubstitute));
    CHECK(step.drive);
  }
  step = mover.update(sense(kTable, 30U, SignalStatus::kSubstitute));
  CHECK(step.result == MoveResult::kNoGyro && step.stop);
}

void driveStraightForItsTime() {  // F19
  Mover mover;
  mover.request({1U, MoveKind::kStraight, 10, -40}, 0U);  // backward for 1 s
  int driving = 0;
  MoveStep step = {false, 0, 0, 0U, false, MoveResult::kNone};
  for (uint32_t nowMs = 10U; nowMs <= 2000U; nowMs += 10U) {
    mover.request({1U, MoveKind::kStraight, 10, -40}, nowMs);
    step = mover.update({nowMs, true, 0U, 0, SignalStatus::kValid});
    if (step.drive) {
      CHECK(step.left == -40 && step.right == -40);  // equal tracks, so heading hold keeps it straight
      ++driving;
    }
    if (step.result != MoveResult::kNone) {
      break;
    }
  }
  CHECK(driving == 99);  // frames from 10 ms up to 1 s
  CHECK(step.result == MoveResult::kDone && step.stop);
  // It doesn't need the gyro: heading hold drives on without it, as for any straight run.
  Mover blind;
  blind.request({1U, MoveKind::kStraight, 5, 30}, 0U);
  CHECK(blind.update({10U, true, 0U, 0, SignalStatus::kError}).drive);
}

void theLinkTimeoutRunsFromTheLastResend() {  // S3
  Mover mover;
  mover.request(turnBy(7U, 90), 1000U);
  CHECK(mover.update(sense(kTable, 1010U)).commandMs == 1000U);
  mover.request(turnBy(7U, 90), 1100U);  // a resend
  CHECK(mover.update(sense(kTable, 1110U)).commandMs == 1100U);
  // With no resends the request's time stays put, so the supervisor's
  // 300 ms timeout stops the robot, and the move then ends as stopped.
  MoveStep step = mover.update(sense(kTable, 1500U));
  CHECK(step.drive && step.commandMs == 1100U);
  MoveInput afterTimeout = sense(kTable, 1510U);
  afterTimeout.driving = false;
  step = mover.update(afterTimeout);
  CHECK(step.result == MoveResult::kStopped && !step.stop && !step.drive);
}

void aFinishedMoveIsNotStartedAgainByALateResend() {  // S1: only a new command moves it again
  Mover mover;
  TurnSim sim = kTable;
  uint32_t nowMs = 0U;
  CHECK(runMove(mover, sim, turnBy(3U, 45), nowMs).result == MoveResult::kDone);
  mover.request(turnBy(3U, 45), nowMs + 10U);
  CHECK(!mover.active());
  mover.request(turnBy(4U, 45), nowMs + 20U);  // a new id is a new move
  CHECK(mover.active());
}

void aCommandAfterAMoveLetsItsIdStartANewMove() {  // F19: a computer that reconnects may pick the same id
  Mover mover;
  TurnSim sim = kTable;
  uint32_t nowMs = 0U;
  CHECK(runMove(mover, sim, turnBy(9U, 45), nowMs).result == MoveResult::kDone);
  mover.cancel();  // the neutral command that comes before every move
  mover.request(turnBy(9U, 45), nowMs + 10U);
  CHECK(mover.active());
  // A command while a move runs still ends it, and keeps its id: a late
  // resend of a move that a command replaced doesn't start it again.
  mover.update(sense(kTable, nowMs + 20U));
  mover.cancel();
  CHECK(mover.update(sense(kTable, nowMs + 30U)).result == MoveResult::kStopped);
  mover.request(turnBy(9U, 45), nowMs + 40U);
  CHECK(!mover.active());
}

void aStopOrAnotherCommandEndsTheMove() {  // S1
  Mover mover;
  mover.request(turnBy(1U, 90), 0U);
  CHECK(mover.update(sense(kTable, 10U)).drive);
  MoveInput stopped = sense(kTable, 20U);
  stopped.driving = false;  // a stop from the remote, the button or the computer
  const MoveStep step = mover.update(stopped);
  CHECK(step.result == MoveResult::kStopped && !step.drive);
  CHECK(!mover.update(sense(kTable, 30U)).drive);  // and it stays ended

  Mover replaced;
  replaced.request(turnBy(1U, 90), 0U);
  replaced.update(sense(kTable, 10U));
  replaced.cancel();  // a drive command took over
  const MoveStep after = replaced.update(sense(kTable, 20U));
  CHECK(after.result == MoveResult::kStopped && !after.drive && !after.stop);
}

void refusedWhenTheSupervisorDoesNotDrive() {  // S1, S5: no neutral command after a stop
  Mover mover;
  mover.request(turnBy(1U, 90), 0U);
  MoveInput refused = sense(kTable, 10U);
  refused.driving = false;  // standby, before the first request went out
  CHECK(mover.update(refused).drive);    // it asks; the supervisor decides
  refused.nowMs = 20U;
  CHECK(mover.update(refused).result == MoveResult::kStopped);  // and was refused
}

// The mover and the real supervisor, frame by frame, as the firmware will run
// them. Returns true if the motors ever got power.
bool runWithSupervisor(Mover& mover, oc::SafetySupervisor& supervisor, TurnSim& sim, const MoveRequest& request,
                       uint32_t& nowMs, MoveResult& result) {
  bool powered = false;
  mover.request(request, nowMs);
  for (int frame = 0; frame < 300; ++frame) {
    nowMs += 10U;
    mover.request(request, nowMs);  // the computer resends it, as S3 wants
    MoveInput input = sense(sim, nowMs);
    input.driving = (supervisor.state() == oc::DriveState::kDriving);
    const MoveStep step = mover.update(input);
    if (step.drive) {
      supervisor.drive(step.left, step.right, step.commandMs);
    }
    if (step.stop) {
      supervisor.stop();
    }
    const oc::MotorOutput out = supervisor.update(nowMs, 255U, true);
    powered = powered || (out.left != 0) || (out.right != 0);
    sim.step(supervisor.commandedLeft(), supervisor.commandedRight());
    if (step.result != MoveResult::kNone) {
      result = step.result;
      break;
    }
  }
  return powered;
}

void aTurnCannotReleaseAHeldStop() {  // S1, S5: the controller's zero is not a neutral command
  // Still spinning the way the turn asks, so the controller first wants zero power.
  oc::SafetySupervisor supervisor;
  supervisor.drive(0, 0, 0U);
  supervisor.stop();  // a held stop, and no neutral command since
  TurnSim sim = kTable;
  sim.rateDps = 220.0;
  Mover mover;
  uint32_t nowMs = 0U;
  MoveResult result = MoveResult::kNone;
  CHECK(!runWithSupervisor(mover, supervisor, sim, turnBy(1U, 90), nowMs, result));
  CHECK(supervisor.state() == oc::DriveState::kStopped);
  CHECK(result == MoveResult::kStopped);

  oc::SafetySupervisor standby;  // the same from power-on (S5)
  sim = kTable;
  sim.rateDps = 220.0;
  Mover fresh;
  result = MoveResult::kNone;
  CHECK(!runWithSupervisor(fresh, standby, sim, turnBy(1U, 90), nowMs, result));
  CHECK(standby.state() == oc::DriveState::kStandby);
}

void aTurnAfterANeutralCommandRuns() {  // F19, S1: the control for the test above
  oc::SafetySupervisor supervisor;
  uint32_t nowMs = 0U;
  supervisor.drive(0, 0, nowMs);  // the deliberate neutral command
  TurnSim sim = kTable;
  Mover mover;
  MoveResult result = MoveResult::kNone;
  CHECK(runWithSupervisor(mover, supervisor, sim, turnBy(1U, 90), nowMs, result));
  CHECK(result == MoveResult::kDone);
}

void movesOutsideTheLimitsAreIgnored() {  // F19
  CHECK(oc::moveRequestValid(turnBy(1U, 720, 180)));
  CHECK(oc::moveRequestValid({1U, MoveKind::kStraight, 100, -100}));
  CHECK(!oc::moveRequestValid(turnBy(0U, 90)));        // id 0 is never a move
  CHECK(!oc::moveRequestValid(turnBy(1U, 0)));
  CHECK(!oc::moveRequestValid(turnBy(1U, 721)));
  CHECK(!oc::moveRequestValid(turnBy(1U, -721)));
  CHECK(!oc::moveRequestValid(turnBy(1U, 90, 9)));
  CHECK(!oc::moveRequestValid(turnBy(1U, 90, 181)));
  CHECK(!oc::moveRequestValid({1U, MoveKind::kStraight, 0, 40}));
  CHECK(!oc::moveRequestValid({1U, MoveKind::kStraight, 101, 40}));
  CHECK(!oc::moveRequestValid({1U, MoveKind::kStraight, 10, 0}));
  CHECK(!oc::moveRequestValid({1U, MoveKind::kStraight, 10, 101}));
  CHECK(!oc::moveRequestValid({1U, static_cast<MoveKind>(3), 10, 10}));
  Mover mover;
  mover.request(turnBy(1U, 800), 0U);
  CHECK(!mover.active());
}

void aStopOrARefusalEndsAStraightMoveToo() {  // S1
  Mover mover;
  mover.request({1U, MoveKind::kStraight, 50, 40}, 0U);
  CHECK(mover.update(sense(kTable, 10U)).drive);
  MoveInput stopped = sense(kTable, 20U);
  stopped.driving = false;  // stopped, or the supervisor never let it start
  const MoveStep step = mover.update(stopped);
  CHECK(step.result == MoveResult::kStopped && !step.drive);
  CHECK(!mover.update(sense(kTable, 30U)).drive);  // driving again doesn't bring the move back
}

void aSecondStraightMoveRunsForItsOwnTime() {  // F19
  Mover mover;
  mover.request({1U, MoveKind::kStraight, 5, 40}, 0U);
  CHECK(mover.update(sense(kTable, 500U)).result == MoveResult::kDone);
  mover.request({2U, MoveKind::kStraight, 5, 40}, 9000U);
  CHECK(mover.update(sense(kTable, 9010U)).drive);
  CHECK(mover.update(sense(kTable, 9490U)).drive);
  CHECK(mover.update(sense(kTable, 9500U)).result == MoveResult::kDone);
}

void aSecondTurnForgetsTheFirst() {  // F19, S7
  Mover mover;
  TurnSim sim = kTable;
  uint32_t nowMs = 0U;
  CHECK(runMove(mover, sim, turnBy(1U, 90), nowMs).result == MoveResult::kDone);
  sim.headingCdeg += 12000.0;  // picked up and put down facing another way
  TurnRun run = runMove(mover, sim, turnBy(2U, 90), nowMs);
  CHECK(run.result == MoveResult::kDone);
  CHECK(run.turnedDeg > 85.0 && run.turnedDeg < 95.0);

  // Held until it gives up, and then let go: the next turn starts at its
  // normal power, and may take as long and be held as long as any other.
  sim.held = true;
  const TurnRun held = runMove(mover, sim, turnBy(3U, 90), nowMs);
  CHECK(held.result == MoveResult::kStuck);
  const TurnRun heldAgain = runMove(mover, sim, turnBy(4U, 90), nowMs);
  CHECK(heldAgain.result == MoveResult::kStuck && heldAgain.frames == held.frames);
  sim.held = false;
  run = runMove(mover, sim, turnBy(5U, 90), nowMs);
  CHECK(run.result == MoveResult::kDone && run.strongest < 100);

  // A turn that ran out of time doesn't take any from the next one.
  sim = TurnSim(99.0, 6.0);
  CHECK(runMove(mover, sim, turnBy(6U, 360, 20), nowMs).result == MoveResult::kTimedOut);
  sim = kTable;
  CHECK(runMove(mover, sim, turnBy(7U, 90), nowMs).result == MoveResult::kDone);
}

void aBriefHoldIsNotStuck() {  // S7: only a whole second at full power is
  Mover mover;
  TurnSim sim = kCarpet;
  uint32_t nowMs = 0U;
  mover.request(turnBy(1U, 720, 180), nowMs);
  int fullPower = 0;
  for (int hold = 0; hold < 3; ++hold) {
    sim.held = true;
    fullPower = 0;
    while (fullPower < 60) {  // 0.6 s at full power
      nowMs += 10U;
      const MoveStep step = mover.update(sense(sim, nowMs));
      CHECK(step.drive);
      if (!step.drive) {
        return;
      }
      fullPower = (step.right == 100) ? (fullPower + 1) : 0;
      sim.step(step.left, step.right);
    }
    sim.held = false;
    for (int i = 0; i < 30; ++i) {  // let go: it turns again
      nowMs += 10U;
      const MoveStep step = mover.update(sense(sim, nowMs));
      CHECK(step.drive);
      sim.step(step.left, step.right);
    }
  }
  CHECK(mover.active());
}

void missedReadsNowAndThenDontAddUp() {  // A5, F1, F19
  Mover mover;
  mover.request(turnBy(1U, 90), 0U);
  HeadingHold hold;
  hold.update({true, 40, 40, 1000U, SignalStatus::kValid});
  uint32_t nowMs = 0U;
  for (int i = 0; i < 3 * oc::config::kHoldSubstituteFrames; ++i) {  // every other read fails
    const SignalStatus status = (i % 2 == 0) ? SignalStatus::kSubstitute : SignalStatus::kValid;
    nowMs += 10U;
    CHECK(mover.update(sense(kTable, nowMs, status)).drive);
    CHECK(hold.update({true, 40, 40, 1300U, status}).state != HoldState::kNoGyro);
  }
}

}  // namespace

void runUnitTests() {
  headingErrorTakesTheShortWay();
  holdsStraightDespiteDrift();
  withoutHoldTheSameRobotDrifts();
  correctsAcrossTheWrapAround();
  signChecks();
  correctionIsLimited();
  onlyForStraightRuns();
  capturesTheHeadingAtTheStartOfEachRun();
  usesTheGyroOnlyWhileItIsValid();
  aSubstituteKeepsTheLastCorrectionBrieflyThenGivesUp();
  aShortSubstituteResumesTheSameHold();
  asubstituteBeforeAnyCaptureGivesNothing();
  turnsByAngleOnAnySurface();
  raisesThePowerWhereTheTracksSkidHard();
  aHeldRobotReportsStuckAndStops();
  aTurnThatNeverGetsThereTimesOut();
  aTurnNeedsTheGyro();
  driveStraightForItsTime();
  theLinkTimeoutRunsFromTheLastResend();
  aFinishedMoveIsNotStartedAgainByALateResend();
  aCommandAfterAMoveLetsItsIdStartANewMove();
  aStopOrAnotherCommandEndsTheMove();
  refusedWhenTheSupervisorDoesNotDrive();
  aTurnCannotReleaseAHeldStop();
  aTurnAfterANeutralCommandRuns();
  movesOutsideTheLimitsAreIgnored();
  aStopOrARefusalEndsAStraightMoveToo();
  aSecondStraightMoveRunsForItsOwnTime();
  aSecondTurnForgetsTheFirst();
  aBriefHoldIsNotStuck();
  missedReadsNowAndThenDontAddUp();
}
