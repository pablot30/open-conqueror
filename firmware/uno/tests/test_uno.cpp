// Tests of the whole firmware on a simulated robot. See README.md.
#include <cstdlib>
#include <string>
#include <vector>

#include "check.h"
#include "robot.h"

namespace oc_test {
int failures = 0;
int checks = 0;
}  // namespace oc_test

namespace {

const char kNeutral[] = "{D,0,0}";
const char kForward[] = "{D,50,50}";
const char kTurn[] = "{M,7,1,720,45}";      // a long turn to the left
const char kStraight[] = "{M,8,2,100,50}";  // 10 s forward
const char kLine[] = "{L,9,35}";
const char kScan[] = "{A,6,5,40}";

void ready() {
  robot.powerOn();
  robot.run(1500U);  // past the gyro's calibration
}

// Everything that can keep the robot moving. Each one, once running, has to
// obey every stop.
enum class Source { kDrive, kTurn, kStraight, kLine, kScan, kRemoteLine, kRemoteArrow };
const Source kSources[] = {Source::kDrive, Source::kTurn,       Source::kStraight,   Source::kLine,
                           Source::kScan,  Source::kRemoteLine, Source::kRemoteArrow};

// Runs the robot for this long while the source keeps asking it to move.
void keepAsking(Source source, uint32_t ms) {
  if (source != Source::kRemoteArrow) {
    robot.run(ms);
    return;
  }
  for (uint32_t t = 0U; t < ms; t += 100U) {
    robot.run(100U);
    robot.repeatKey();
  }
}

// Starts moving from any state, and leaves the robot moving.
void start(Source source) {
  robot.keepSending("");
  const bool fromComputer = (source != Source::kRemoteLine) && (source != Source::kRemoteArrow);
  if (fromComputer) {
    robot.send(kNeutral);
  }
  uint32_t untilMoving = 200U;
  switch (source) {
    case Source::kDrive:
      robot.keepSending(kForward);
      break;
    case Source::kTurn:
      robot.keepSending(kTurn);
      break;
    case Source::kStraight:
      robot.keepSending(kStraight);
      break;
    case Source::kLine:
      robot.keepSending(kLine);
      untilMoving = 1500U;  // it stands still for a second first
      break;
    case Source::kScan:
      robot.keepSending(kScan);
      untilMoving = 1500U;
      break;
    case Source::kRemoteLine:
      robot.pressKey(kKeyOne);
      untilMoving = 1500U;
      break;
    case Source::kRemoteArrow:
      robot.pressKey(kKeyUp);
      break;
  }
  keepAsking(source, untilMoving);
  CHECK(!robot.stopped());
}

// After a stop: brakes within 150 ms (S1), and stays stopped for two seconds
// while the source keeps asking.
void staysStopped(Source source) {
  robot.run(150U);
  CHECK(robot.stopped());
  CHECK(!robot.standby());  // braked, not coasting
  robot.everPowered = false;
  keepAsking(source, 2000U);
  CHECK(!robot.everPowered);
}

void pressModeButton() {
  robot.modeButton = true;
  robot.run(50U);
  CHECK(robot.stopped());  // already while it's held, not only once it's let go
  robot.modeButton = false;
}

// --- Power-on ---

void powersOnWithTheMotorsOff() {  // S5, S4: also after a reset while the computer keeps driving
  robot.keepSending(kForward);
  robot.powerOn();
  CHECK(robot.standby());
  robot.run(3000U);
  CHECK(!robot.everPowered && robot.standby());
}

void nothingButANeutralArmsIt() {  // S5
  const char* const messages[] = {"{D,0,50}", "{D,50,0}", kTurn, kStraight, kLine, kScan, "{D,0}", "{C}", "{P,90,90}"};
  ready();
  for (const char* message : messages) {
    robot.keepSending(message);
    robot.run(300U);
    robot.keepSending(kForward);
    robot.run(300U);
  }
  CHECK(!robot.everPowered);
}

void isReadyInTimeAndSaysWhoItIs() {  // T6, F13, D4
  robot.powerOn();
  robot.run(3000U);
  CHECK(robot.messages("V,").size() == 1U);
  const std::vector<std::string> sensors = robot.messages("G,");
  // {G,heading,rate,gyroStatus,...}: 0 is valid.
  CHECK(!sensors.empty() && (sensors.back().compare(0U, 8U, "G,0,0,0,") == 0));
}

void centresTheCameraThenLetsGo() {  // F14
  robot.powerOn();
  robot.run(100U);
  CHECK(robot.pan == 90 && robot.tilt == 90 && !robot.servosReleased);
  robot.run(1000U);
  CHECK(robot.servosReleased);
}

// --- Driving ---

void eachTrackTurnsTheWayItIsTold() {  // F2, F3
  ready();
  const int directions[][2] = {{1, 1}, {-1, -1}, {-1, 1}, {1, -1}, {1, 0}, {0, 1}, {-1, 0}, {0, -1}};
  robot.send(kNeutral);
  for (const auto& way : directions) {
    robot.send("{D," + std::to_string(way[0] * 60) + "," + std::to_string(way[1] * 60) + "}");
    robot.run(30U);
    CHECK((robot.left() > 0) == (way[0] > 0) && (robot.left() < 0) == (way[0] < 0));
    CHECK((robot.right() > 0) == (way[1] > 0) && (robot.right() < 0) == (way[1] < 0));
  }
}

void holdsItsHeadingWhileDrivingStraight() {  // F1, T4: the correction has the right sign on the real tracks
  ready();
  robot.driftDps = 3.0;
  robot.send(kNeutral);
  robot.keepSending(kForward);
  robot.run(8000U);
  CHECK(robot.headingDeg < 5.0 && robot.headingDeg > -5.0);  // 24 degrees without it
  CHECK(robot.left() > robot.right());
}

void turnsByTheAngleItIsAsked() {  // F19
  ready();
  robot.send(kNeutral);
  robot.keepSending("{M,3,1,-90,90}");
  robot.run(4000U);
  CHECK(robot.headingDeg < -85.0 && robot.headingDeg > -95.0);
  CHECK(robot.stopped());
  CHECK(robot.messages("R,3,1,").size() == 1U);  // done, reported once
}

void aNewCommandTakesOver() {  // F19, F6, F10
  const Source modes[] = {Source::kTurn, Source::kStraight, Source::kLine, Source::kScan, Source::kRemoteLine};
  ready();
  for (Source mode : modes) {
    start(mode);
    robot.keepSending("{D,-30,-30}");
    robot.run(200U);
    CHECK(robot.left() < 0 && robot.right() < 0);
    start(mode);
    robot.keepSending("");
    robot.pressKey(kKeyUp);
    robot.run(100U);
    CHECK(robot.left() > 0 && robot.right() > 0);
    robot.run(1500U);  // the key was let go: nothing of the old mode is left
    CHECK(robot.stopped());
  }
}

// --- Stops: every kind of stop, for everything that can move the robot ---

void theModeButtonStopsEverything() {  // S1, F9
  ready();
  for (Source source : kSources) {
    start(source);
    pressModeButton();
    staysStopped(source);
  }
}

void theModeButtonNeverStartsAnything() {  // F9, S5
  ready();
  pressModeButton();
  robot.run(3000U);
  robot.send(kNeutral);  // armed, and still nothing to do
  pressModeButton();
  robot.run(3000U);
  CHECK(!robot.everPowered);
}

void theOkKeyStopsEverything() {  // S1, S2: the remote needs no computer
  ready();
  for (Source source : kSources) {
    start(source);
    robot.pressKey(kKeyOk);
    robot.run(20U);
    staysStopped(source);
  }
}

void theComputersStopStopsEverything() {  // S1, F4
  const char* const stops[] = {"{S}", "{\"N\":100}"};  // ours, and the camera board's when a client leaves
  ready();
  for (const char* stop : stops) {
    for (Source source : kSources) {
      start(source);
      robot.send(stop);
      robot.run(20U);
      staysStopped(source);
    }
  }
}

void silenceStopsWhatTheComputerStarted() {  // S3
  const Source fromComputer[] = {Source::kDrive, Source::kTurn, Source::kStraight, Source::kLine, Source::kScan};
  ready();
  for (Source source : fromComputer) {
    start(source);
    robot.keepSending("");
    robot.run(190U);  // the last message was at most 100 ms ago
    CHECK(!robot.stopped());
    robot.run(130U);
    CHECK(robot.stopped());
    robot.clear();
    robot.run(200U);
    const std::vector<std::string> telemetry = robot.messages("T,");
    CHECK(!telemetry.empty() && (telemetry.back().substr(telemetry.back().rfind(',')) == ",1"));  // the fault
    robot.keepSending(kForward);  // the link comes back, without a neutral
    robot.run(1000U);
    CHECK(robot.stopped());
  }
}

void anEmptyBatteryStopsEverything() {  // S9
  ready();
  for (Source source : kSources) {
    robot.batteryVolts = 7.4;
    robot.run(1000U);
    start(source);
    robot.batteryVolts = 6.0;
    robot.run(1000U);  // the reading is filtered
    staysStopped(source);
    robot.keepSending("");
    robot.send(kNeutral);  // it won't drive either
    robot.keepSending(kForward);
    robot.run(500U);
    CHECK(robot.stopped());
  }
}

void aBrokenBatterySensorStopsEverything() {  // S9: without a reading, the cutoff can't work
  ready();
  for (Source source : kSources) {
    robot.batteryAdc = -1;
    robot.run(2000U);
    start(source);
    robot.batteryAdc = 1023;  // reads 38 V, so it doesn't look empty
    robot.run(150U);
    staysStopped(source);
  }
}

void motorsNeverGetMoreThanSixVolts() {  // S10
  robot.batteryVolts = 8.4;  // two full cells
  ready();
  robot.send(kNeutral);
  robot.keepSending("{D,100,100}");
  robot.run(1000U);
  CHECK(robot.highestVolts > 5.8 && robot.highestVolts < 6.05);  // 1% for the ADC's steps
  const Source modes[] = {Source::kTurn, Source::kStraight, Source::kLine, Source::kScan};
  for (Source mode : modes) {
    start(mode);
    robot.run(4000U);
  }
  robot.held = true;  // a turn goes up to full power
  start(Source::kTurn);
  robot.run(3000U);
  CHECK(robot.highestVolts < 6.05);
}

void lineTrackingStartsFromAStop() {  // S6
  const Source before[] = {Source::kDrive, Source::kTurn, Source::kStraight, Source::kRemoteArrow};
  ready();
  for (Source source : before) {
    start(source);
    robot.keepSending("");
    robot.pressKey(kKeyOne);
    robot.run(20U);
    robot.everPowered = false;
    robot.run(900U);
    CHECK(!robot.everPowered);
    robot.run(500U);
    CHECK(!robot.stopped());
  }
  start(Source::kDrive);
  robot.keepSending(kLine);
  robot.run(20U);
  robot.everPowered = false;
  robot.run(900U);
  CHECK(!robot.everPowered);
}

void aTurnThatIsHeldGivesUp() {  // S7
  ready();
  robot.held = true;
  robot.send(kNeutral);
  robot.keepSending(kTurn);
  robot.run(5000U);
  CHECK(robot.stopped());
  CHECK(robot.messages("R,7,2,").size() == 1U);  // stuck
}

void losingTheGyroStopsWhatNeedsIt() {  // F19, F6: turning blind would never end
  const Source needGyro[] = {Source::kTurn, Source::kLine, Source::kScan, Source::kRemoteLine};
  ready();
  for (Source source : needGyro) {
    robot.gyroAnswers = true;
    robot.run(500U);
    start(source);
    robot.gyroAnswers = false;
    robot.run(200U);
    staysStopped(source);
  }
}

void drivesOnWithoutTheGyro() {  // F1: it only loses the correction
  ready();
  robot.gyroAnswers = false;
  robot.send(kNeutral);
  robot.keepSending(kForward);
  robot.run(1000U);
  CHECK(robot.left() > 0 && robot.left() == robot.right());
}

// --- Line tracking ---

void findsTheLineAndFollowsIt() {  // F6, T5
  ready();
  start(Source::kRemoteLine);
  robot.run(10000U);
  CHECK(robot.left() > 0 && robot.right() > 0);
  CHECK(robot.headingDeg < 15.0 && robot.headingDeg > -15.0);
  CHECK(robot.calibrationsStored == 1);
  CHECK(robot.green > 0U && robot.red == 0U && robot.blue == 0U);
}

// --- Scan ---

// The numbers in a message, after its letter.
std::vector<int> numbers(const std::string& message) {
  std::vector<int> found;
  for (size_t at = message.find(','); at != std::string::npos; at = message.find(',', at + 1U)) {
    found.push_back(std::atoi(message.c_str() + at + 1U));
  }
  return found;
}

void scansOnceRoundAndSaysTheAngles() {  // F21, D4
  ready();
  robot.lineOnFloor = false;
  start(Source::kScan);
  CHECK(robot.red == 0U && robot.green > 0U && robot.blue > 0U);
  robot.run(4000U);
  robot.echoes = false;  // {A,seq,mode,phase,distance,filtered,angle}
  robot.run(300U);
  CHECK(numbers(robot.messages("A,").back()).at(3) == 0);
  robot.echoes = true;
  robot.run(15000U);
  CHECK(robot.stopped());
  CHECK(robot.messages("Z,6,5,9").size() == 1U);
  CHECK(robot.headingDeg > 350.0 && robot.headingDeg < 370.0);
  const std::vector<std::string> samples = robot.messages("A,");
  int last = 0;
  for (const std::string& sample : samples) {
    const std::vector<int> n = numbers(sample);
    CHECK(n.size() == 6U && n.at(1) == 5 && n.at(5) >= last - 1 && n.at(5) - last < 15);
    CHECK(n.at(3) == 0 || n.at(3) == 1000);
    last = n.back();
  }
  CHECK(last > 345);
}

// --- Timing and reports ---

void aHangTripsTheWatchdog() {  // S4
  ready();
  CHECK(robot.watchdogOn && !robot.watchdogBit);
  robot.gyroHangsMs = 300U;
  robot.run(400U);
  CHECK(robot.watchdogBit);
}

void runsAHundredFramesASecond() {  // T1
  ready();
  robot.gyroReads = 0U;
  robot.run(1000U);
  CHECK(robot.gyroReads == 100U);
}

void neverWaitsForTheSerialPort() {  // T2
  ready();
  start(Source::kLine);
  for (int i = 0; i < 100; ++i) {
    robot.send("{V}{C}{V}{X}{C}");
    robot.pressKey(kKeyOne);
    robot.run(20U);
  }
  CHECK(robot.waitedForSerial == 0U);
}

void aResultSurvivesABusyLink() {  // F19: without it the computer can't tell that the move ended
  ready();
  robot.send(kNeutral);
  robot.send("{M,5,2,3,50}");  // 0.3 s forward
  for (int i = 0; i < 40; ++i) {
    robot.send("{X}{X}{X}");  // the short answers keep the transmit buffer full
    robot.run(10U);
    robot.send("{M,5,2,3,50}");
  }
  robot.run(500U);
  CHECK(robot.messages("R,5,1,").size() == 1U);
}

void theLedShowsTheState() {  // F5, F15
  ready();
  CHECK(robot.red > 0U && robot.red == robot.blue && robot.green == 0U);  // violet
  const double volts[] = {6.8, 6.0};  // low, then empty
  for (double level : volts) {
    robot.batteryVolts = level;
    robot.run(1000U);
    bool on = false;
    bool off = false;
    for (int i = 0; i < 60; ++i) {
      robot.run(30U);
      on = on || (robot.red > 0U);
      off = off || (robot.red == 0U);
      CHECK(robot.blue == 0U && robot.green == 0U);
    }
    CHECK(on && off);  // flashing red
  }
}

struct Test {
  const char* name;
  void (*run)();
};

#define TEST(name) {#name, name}
const Test kTests[] = {
    TEST(powersOnWithTheMotorsOff),
    TEST(nothingButANeutralArmsIt),
    TEST(isReadyInTimeAndSaysWhoItIs),
    TEST(centresTheCameraThenLetsGo),
    TEST(eachTrackTurnsTheWayItIsTold),
    TEST(holdsItsHeadingWhileDrivingStraight),
    TEST(turnsByTheAngleItIsAsked),
    TEST(aNewCommandTakesOver),
    TEST(theModeButtonStopsEverything),
    TEST(theModeButtonNeverStartsAnything),
    TEST(theOkKeyStopsEverything),
    TEST(theComputersStopStopsEverything),
    TEST(silenceStopsWhatTheComputerStarted),
    TEST(anEmptyBatteryStopsEverything),
    TEST(aBrokenBatterySensorStopsEverything),
    TEST(motorsNeverGetMoreThanSixVolts),
    TEST(lineTrackingStartsFromAStop),
    TEST(aTurnThatIsHeldGivesUp),
    TEST(losingTheGyroStopsWhatNeedsIt),
    TEST(drivesOnWithoutTheGyro),
    TEST(findsTheLineAndFollowsIt),
    TEST(scansOnceRoundAndSaysTheAngles),
    TEST(aHangTripsTheWatchdog),
    TEST(runsAHundredFramesASecond),
    TEST(neverWaitsForTheSerialPort),
    TEST(aResultSurvivesABusyLink),
    TEST(theLedShowsTheState),
};

}  // namespace

// With a test's name, runs that test. Without, starts itself again for each
// one: the firmware keeps its state in globals, so only a new process is a
// robot that has just been switched on.
int main(int argc, char** argv) {
  if (argc > 1) {
    for (const Test& test : kTests) {
      if (std::string(argv[1]) == test.name) {
        test.run();
        std::printf("%s: %d checks, %d failed\n", test.name, oc_test::checks, oc_test::failures);
        return (oc_test::failures == 0) ? 0 : 1;
      }
    }
    std::printf("no test called %s\n", argv[1]);
    return 2;
  }
  int failed = 0;
  for (const Test& test : kTests) {
    std::fflush(stdout);
    if (std::system(("\"" + std::string(argv[0]) + "\" " + test.name).c_str()) != 0) {
      ++failed;
      std::printf("FAILED: %s\n", test.name);
    }
  }
  std::printf("%d of %d tests failed\n", failed, static_cast<int>(sizeof(kTests) / sizeof(kTests[0])));
  return (failed == 0) ? 0 : 1;
}
