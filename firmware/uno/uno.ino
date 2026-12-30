// open-conqueror UNO firmware. Drives both tracks from the computer, stops on
// command, on the MODE button and when the link goes quiet, and reports its
// state and health. Work runs in 10 ms frames. See firmware/README.md.
// This file only connects the units; each unit lives in its own folder.

#include <avr/wdt.h>

#include <avoid.h>
#include <battery.h>
#include <board.h>
#include <button.h>
#include <diagnostics.h>
#include <follow.h>
#include <gyro.h>
#include <ir.h>
#include <led.h>
#include <line.h>
#include <linefollow.h>
#include <link.h>
#include <motion.h>
#include <pinchange.h>
#include <safety.h>
#include <scan.h>
#include <scheduler.h>
#include <selfcheck.h>
#include <selfdrive.h>
#include <servos.h>
#include <ultrasonic.h>

#include "src/version.h"

namespace {

// The link protocol's version, sent in the version message. 1 was the
// walking skeleton; 2 added the battery status to telemetry, the health
// message, and this field; 3 adds the sensor message;
// 4 adds the optional speed in the camera message; 5 adds the ultrasonic
// distance and its status to the sensor message; 6 adds the IR message;
// 7 adds the heading hold's state and correction to the sensor message;
// 8 moves the longest frame time and the battery status from telemetry to
// the health message, wraps telemetry's ms at 65536 and sends the sensor
// message 4 times a second instead of 5, to keep the link under half full;
// 9 adds moves: the move message from the computer and the result message;
// 10 adds line tracking: its messages, and fewer of the others while it runs;
// 11 adds "no floor" (8) to telemetry's faults;
// 12 adds the modes that drive by distance: {A} both ways, and {Z};
// 13 adds follow to them;
// 14 adds the self-check: mode 4 in {A} and {Z}, and its report {Q};
// 15 adds the scan: mode 5 in {A} and {Z}, with its angle at the end of {A}.
const int32_t kProtocolVersion = 15;

// Periodic work, in frames of 10 ms. Phases keep messages apart.
const uint32_t kBatteryEveryFrames = 2U;     // 20 ms
const uint32_t kTelemetryEveryFrames = 10U;  // 100 ms
const uint32_t kHealthEveryFrames = 100U;    // 1 s
const uint32_t kHealthPhase = 5U;            // between two telemetry messages
const uint32_t kSensorsEveryFrames = 25U;    // 250 ms: 4 a second
const uint32_t kSensorsPhase = 7U;           // never in the same frame as telemetry or health
// While a mode runs, its message goes out 10 times a second, so
// telemetry and sensors make room for it (link budget in firmware/README.md).
const uint32_t kLineEveryFrames = 10U;       // 100 ms
const uint32_t kLinePhase = 3U;
const uint32_t kLineTelemetryEveryFrames = 20U;  // 200 ms
const uint32_t kLineSensorsEveryFrames = 100U;   // 1 s
const uint32_t kLedEveryFrames = 2U;         // 50 updates a second
const uint32_t kLedPhase = 1U;
const uint32_t kGyroRetryFrames = 100U;      // try to wake a missing gyro once a second

// MODE button debounce time.
const uint32_t kModeButtonDebounceMs = 30U;

oc::FrameClock frameClock;
oc::Stopwatch frameWork;
oc::Parser parser;
oc::SafetySupervisor safety;
oc::BatteryMonitor battery;
oc::Diagnostics diagnostics;
oc::Debouncer modeButton(kModeButtonDebounceMs);
oc::HeadingGyro gyro;
oc::ServoRamp servoRamp;
oc::Ranger ranger;
oc::RemoteDriver remote;
oc::HeadingHold headingHold;
oc::HoldOutput holdOutput = {0, oc::HoldState::kOff};
oc::Mover mover;
oc::LineFollower lineFollower;
oc::Avoider avoider;
oc::Follower follower;
oc::SelfCheck checker;
oc::Scanner scanner;
bool checkPending = false;      // its report still has to be sent
bool checkOnLed = false;        // and is being shown on the LED
uint32_t checkDoneMs = 0U;
oc::LineCalibration lineCalibration = {{0U, 0U, 0U}, {0U, 0U, 0U}};  // the stored one (T5)
bool lineCalibrated = false;
oc::LineReadings lineReadings = {{0U, 0U, 0U}};  // this frame's
oc::FloorWatch floorWatch;

// A move's result waits here until the transmit buffer has room for it, so
// it is never lost to a full buffer and the frame never waits (T2).
struct MoveReport {
  bool pending;
  uint8_t id;
  oc::MoveResult result;
  int32_t turnedCdeg;
};
MoveReport moveReport = {false, 0U, oc::MoveResult::kNone, 0};

struct LineReport {
  bool pending;
  uint8_t id;
  oc::LineResult result;
};
LineReport lineReport = {false, 0U, oc::LineResult::kNone};
struct ModeReport {
  bool pending;
  uint8_t id;
  oc::ModeId mode;
  oc::ModeResult result;
};
ModeReport modeReport = {false, 0U, oc::ModeId::kAvoid, oc::ModeResult::kNone};
bool calibrationWanted = false;  // {C} came, or a sweep finished

bool gyroReady = false;
uint16_t irWidths[oc::kIrMaxPulses];
oc::IrCode lastIrCode = {oc::IrKind::kNone, 0U, 0U};
bool lastIrWasRepeat = false;
uint16_t lastValidDistanceMm = 0U;
bool echoArrived = false;  // since the modes last ran
oc::Signal<uint16_t> distance = {0U, oc::SignalStatus::kInit};
oc::Rgb ledShown = {1U, 1U, 1U};  // not a real colour, so the first update is sent

oc::MotorOutput lastOutput = {false, 0, 0};

// Closes a message and sends it, only if it fits in the transmit buffer, so a frame never
// waits on the serial port (T2). Returns whether it was sent.
bool send(oc::MessageWriter& message) {
  message.finish();
  const uint8_t length = message.length();
  // One more byte for the newline, which makes the output readable in a
  // serial monitor. Parsers ignore it, because it's outside the braces.
  if ((length > 0U) && (Serial.availableForWrite() > static_cast<int>(length))) {
    Serial.write(message.data(), length);
    Serial.write('\n');
    return true;
  }
  return false;
}

void sendVersion() {
  oc::MessageWriter message('V');
  message.field(OC_FIRMWARE_VERSION);
  message.field(OC_GIT_COMMIT);
  message.field(kProtocolVersion);
  send(message);
}

void sendError() {
  oc::MessageWriter message('E');
  message.field(static_cast<int32_t>(1));  // 1: message not understood
  send(message);
}

uint8_t faultFlags() {
  uint8_t flags = 0U;
  if (safety.linkTimedOut()) {
    flags |= 0x01U;
  }
  if (battery.level() == oc::BatteryLevel::kLow) {
    flags |= 0x02U;
  }
  if (battery.level() == oc::BatteryLevel::kCritical) {
    flags |= 0x04U;
  }
  if (safety.noFloor()) {
    flags |= 0x08U;
  }
  return flags;
}

// {T,ms,state,left,right,mV,faults}: 10 a second. ms is the time since
// power-on modulo 65536, so it never takes more than 5 digits. Fields that
// change slowly go in the health message, to keep the link under half full.
void sendTelemetry(uint32_t nowMs) {
  oc::MessageWriter message('T');
  message.field(static_cast<int32_t>(nowMs & 0xFFFFU));
  message.field(static_cast<int32_t>(safety.state()));
  message.field(lastOutput.left);
  message.field(lastOutput.right);
  message.field(static_cast<int32_t>(battery.millivolts()));
  message.field(static_cast<int32_t>(faultFlags()));
  send(message);
}

// {H,skipped,frame,bstat,event0,event1,...}: once a second. Frames skipped
// since power-on, the longest frame's work since the last health message in
// microseconds (T2), the battery reading's signal status, then every
// diagnostic event's state in EventId order.
void sendHealth() {
  const oc::SignalStatus batteryStatus =
      oc::signalStatusFor(diagnostics.status(oc::EventId::kBatterySensor));
  oc::MessageWriter message('H');
  message.field(static_cast<int32_t>(frameClock.skipped()));
  message.field(static_cast<int32_t>(frameWork.longestUs()));
  message.field(static_cast<int32_t>(batteryStatus));
  frameWork.reset();
  for (uint8_t i = 0U; i < oc::Diagnostics::kEventCount; ++i) {
    message.field(static_cast<int32_t>(diagnostics.status(static_cast<oc::EventId>(i))));
  }
  send(message);
}

// {K,address,command,kind}: kind 0 is a key's code (the first two frame
// bytes, then the command), 1 is its repeat code, sent once per hold, and 2
// is a burst of pulses we couldn't read (address holds how many), and 3 says
// the held key stopped sending codes, so the robot stopped (F10).
void sendIr(uint16_t address, uint8_t command, int32_t kind) {
  oc::MessageWriter message('K');
  message.field(static_cast<int32_t>(address));
  message.field(static_cast<int32_t>(command));
  message.field(kind);
  send(message);
}

// The mode with this number, of those built on SelfDrive.
oc::SelfDrive& selfDrive(oc::ModeId mode) {
  switch (mode) {
    case oc::ModeId::kFollow:
      return follower;
    case oc::ModeId::kCheck:
      return checker;
    case oc::ModeId::kScan:
      return scanner;
    case oc::ModeId::kAvoid:
    default:
      return avoider;
  }
}

// The one of them that is running, or null. At most one runs at a time.
oc::SelfDrive* runningSelfDrive() {
  if (avoider.active()) {
    return &avoider;
  }
  if (follower.active()) {
    return &follower;
  }
  if (checker.active()) {
    return &checker;
  }
  if (scanner.active()) {
    return &scanner;
  }
  return nullptr;
}

bool modeActive() { return lineFollower.active() || (runningSelfDrive() != nullptr); }

// Another command takes over from whatever is running.
void cancelRuns() {
  mover.cancel();
  lineFollower.cancel();
  avoider.cancel();
  follower.cancel();
  checker.cancel();
  scanner.cancel();
}

// A key on the remote starts a mode. S6: it starts from a stop, whatever was
// running. The key is the deliberate command that S5 asks for.
void prepareLocalStart(uint32_t nowMs) {
  cancelRuns();
  safety.stop();
  safety.drive(0, 0, nowMs);
}

void startLocal(oc::ModeId mode, uint32_t nowMs) {
  oc::SelfDrive& run = selfDrive(mode);
  // The self-check starts without a floor too: it then checks everything but
  // the tracks. It doesn't use the speed.
  if (!run.active() && (!safety.noFloor() || (mode == oc::ModeId::kCheck))) {
    prepareLocalStart(nowMs);
    run.startLocal(oc::config::kSelfDriveDefaultSpeedPercent, nowMs);
  }
}

// Hands the remote's request to the safety supervisor, like every other
// source of commands. A key pressed afresh sends a neutral command first,
// which is the deliberate command the supervisor wants after a stop (S5).
void applyRemote(const oc::RemoteRequest& request, uint32_t nowMs) {
  if (request.action == oc::RemoteAction::kStop) {
    safety.stop();
  } else if (request.action == oc::RemoteAction::kDrive) {
    cancelRuns();
    if (request.newPress) {
      safety.drive(0, 0, nowMs);
    }
    safety.drive(request.left, request.right, nowMs);
  } else if (request.action == oc::RemoteAction::kStartLine) {
    if (!lineFollower.active() && !safety.noFloor()) {
      prepareLocalStart(nowMs);
      lineFollower.startLocal(oc::config::kLineDefaultSpeedPercent, nowMs);
    }
  } else if (request.action == oc::RemoteAction::kStartAvoid) {
    startLocal(oc::ModeId::kAvoid, nowMs);
  } else if (request.action == oc::RemoteAction::kStartFollow) {
    startLocal(oc::ModeId::kFollow, nowMs);
  } else if (request.action == oc::RemoteAction::kStartCheck) {
    startLocal(oc::ModeId::kCheck, nowMs);
  } else {
    // Nothing to do.
  }
}

// Reads a finished IR frame, if there is one, and reports it.
void updateIr(uint32_t nowMs) {
  uint8_t pulses = 0U;
  if (oc::ir_hw::takeFrame(irWidths, pulses)) {
    const oc::IrCode code = oc::decodeNec(irWidths, pulses);
    switch (code.kind) {
      case oc::IrKind::kFrame:
        lastIrCode = code;
        lastIrWasRepeat = false;
        sendIr(code.address, code.command, 0);
        applyRemote(remote.onKey(oc::keyFor(code), nowMs), nowMs);
        break;
      case oc::IrKind::kRepeat:
        if (!lastIrWasRepeat) {
          sendIr(lastIrCode.address, lastIrCode.command, 1);
          lastIrWasRepeat = true;
        }
        applyRemote(remote.onRepeat(nowMs), nowMs);
        break;
      case oc::IrKind::kUnreadable:
        // Ambient light flickers into a few pulses; a real remote sends many.
        if (pulses >= oc::config::kIrReportMinPulses) {
          sendIr(pulses, 0U, 2);
        }
        break;
      case oc::IrKind::kNone:
      default:
        break;
    }
  }
  const oc::RemoteRequest release = remote.update(nowMs);
  if (release.action == oc::RemoteAction::kStop) {
    sendIr(0U, 0U, 3);  // the held key stopped sending codes
  }
  applyRemote(release, nowMs);
}

void handle(const oc::Command& command, uint32_t nowMs) {
  switch (command.type) {
    case oc::CommandType::kDrive:
      cancelRuns();
      safety.drive(command.left, command.right, nowMs);
      break;
    case oc::CommandType::kMove:
      if (!modeActive()) {
        mover.request(command.move, nowMs);  // a new move, or a resend that keeps it alive (S3)
      }
      break;
    case oc::CommandType::kLine:
      if (!lineFollower.active() && safety.noFloor()) {
        lineReport = {true, command.lineId, oc::LineResult::kNoFloor};  // S8: it starts by turning
      } else if (!mover.active() && (runningSelfDrive() == nullptr)) {
        lineFollower.request(command.lineId, command.lineSpeed, nowMs);  // a new run, or a resend (S3)
      }
      break;
    case oc::CommandType::kMode:
      if (!modeActive() && safety.noFloor() && (command.mode != oc::ModeId::kCheck)) {
        modeReport = {true, command.lineId, command.mode, oc::ModeResult::kNoFloor};
      } else if (!mover.active() && !lineFollower.active()) {
        oc::SelfDrive& wanted = selfDrive(command.mode);
        const oc::SelfDrive* const running = runningSelfDrive();
        if ((running == nullptr) || (running == &wanted)) {
          wanted.request(command.lineId, command.lineSpeed, nowMs);
        }
      } else {
        // Something else is running, and only a drive or a stop ends it.
      }
      break;
    case oc::CommandType::kCalibration:
      calibrationWanted = true;
      break;
    case oc::CommandType::kStop:
      safety.stop();
      break;
    case oc::CommandType::kVersion:
      sendVersion();
      break;
    case oc::CommandType::kCamera:
      servoRamp.setTarget(command.pan, command.tilt,
                          command.hasSpeed ? command.speed : oc::config::kServoDefaultSpeedDps);
      break;
    case oc::CommandType::kInvalid:
      sendError();
      break;
    case oc::CommandType::kNone:
    default:
      break;
  }
}

oc::MonitorResult resultOf(bool passed) {
  return passed ? oc::MonitorResult::kPassed : oc::MonitorResult::kFailed;
}

oc::SignalStatus gyroStatus() {
  if (!gyro.calibrated()) {
    return oc::SignalStatus::kInit;
  }
  return oc::signalStatusFor(diagnostics.status(oc::EventId::kGyroComms));
}

// {G,heading,rate,gyroStatus,distance,distanceStatus,hold,correction}:
// heading in hundredths of a degree since power-on, turn rate in hundredths
// of a degree per second, distance in millimetres, the heading hold's state
// (0 off, 1 holding, 2 substitute, 3 no gyro) and its correction in tenths of
// a percent, positive turning left.
void sendSensors() {
  oc::MessageWriter message('G');
  message.field(static_cast<int32_t>(gyro.headingCdeg()));
  message.field(gyro.rateCdps());
  message.field(static_cast<int32_t>(gyroStatus()));
  message.field(static_cast<int32_t>(distance.value));
  message.field(static_cast<int32_t>(distance.status));
  message.field(static_cast<int32_t>(holdOutput.state));
  message.field(static_cast<int32_t>(holdOutput.correctionPermille));
  send(message);
}

void updateGyro(uint32_t frames) {
  if (!gyroReady) {
    if (oc::every(frames, kGyroRetryFrames, 0U)) {
      gyroReady = oc::gyro_hw::begin();
    }
    diagnostics.report(oc::EventId::kGyroComms, resultOf(gyroReady));
    return;
  }
  int16_t raw = 0;
  const bool ok = oc::gyro_hw::readZ(raw);
  diagnostics.report(oc::EventId::kGyroComms, resultOf(ok));
  if (ok) {
    gyro.update(raw);
  } else {
    gyro.missedFrame();  // keeps the last rate, as a substitute
  }
}

// Times the echo without waiting (T2) and keeps the distance and its status.
void updateUltrasonic(uint32_t nowMs) {
  uint32_t echoWidthUs = 0U;
  const bool echoComplete = oc::ultrasonic_hw::takeEcho(echoWidthUs);
  const oc::PingStep step = ranger.update(nowMs, echoComplete, echoWidthUs);
  if (step.resultReady) {
    diagnostics.report(oc::EventId::kUltrasonicEcho, resultOf(step.echoOk));
    echoArrived = step.echoOk;
  }
  if (step.trigger) {
    oc::ultrasonic_hw::trigger();
  }
  distance = oc::qualify<uint16_t>(ranger.lastDistanceMm(), diagnostics.status(oc::EventId::kUltrasonicEcho),
                                   lastValidDistanceMm, oc::config::kUltrasonicSafeMm);
}

// The gyro's status for heading hold and moves: an error while the
// diagnostics table switches heading hold off.
oc::SignalStatus gyroStatusForMotion() {
  if (diagnostics.inhibited(oc::kInhibitHeadingHold)) {
    return oc::SignalStatus::kError;
  }
  return gyroStatus();
}

// {R,id,result,turned}: once, when a move ends. result is a MoveResult;
// turned is in hundredths of a degree since the move began, positive left.
void sendMoveReport() {
  if (!moveReport.pending) {
    return;
  }
  oc::MessageWriter message('R');
  message.field(static_cast<int32_t>(moveReport.id));
  message.field(static_cast<int32_t>(moveReport.result));
  message.field(moveReport.turnedCdeg);
  if (send(message)) {
    moveReport.pending = false;
  }  // otherwise it tries again next frame
}

// Moves (F19): a running move asks the safety supervisor for tracks, or for
// a stop when it ends. The supervisor decides, as for every other command.
void updateMover(uint32_t nowMs) {
  oc::MoveInput input;
  input.nowMs = nowMs;
  input.driving = (safety.state() == oc::DriveState::kDriving);
  input.headingCdeg = gyro.headingCdeg();
  input.rateCdps = gyro.rateCdps();
  input.gyro = gyroStatusForMotion();
  const oc::MoveStep step = mover.update(input);
  if (step.drive) {
    safety.drive(step.left, step.right, step.commandMs);
  }
  if (step.stop) {
    safety.stop();
  }
  if (step.result != oc::MoveResult::kNone) {
    moveReport = {true, mover.id(), step.result, mover.turnedCdeg()};
  }
}

// {L,seq,phase,rate,left,middle,right}: 10 a second while tracking a line.
// seq counts the messages modulo 100, so the 100 ms steps can be told apart
// when the Wi-Fi delivers them in bunches. rate is the gyro's, in degrees a
// second. The rest is how dark each sensor sees, in percent.
void sendLine(uint32_t frames) {
  const oc::LinePosition& position = lineFollower.position();
  oc::MessageWriter message('L');
  message.field(static_cast<int32_t>((frames / kLineEveryFrames) % 100U));
  message.field(static_cast<int32_t>(lineFollower.phase()));
  message.field(gyro.rateCdps() / 100);
  for (uint8_t dark : position.dark) {
    message.field(static_cast<int32_t>(dark));
  }
  send(message);
}

// {F,id,result}: once, when line tracking ends. result is a LineResult.
void sendLineReport() {
  if (!lineReport.pending) {
    return;
  }
  oc::MessageWriter message('F');
  message.field(static_cast<int32_t>(lineReport.id));
  message.field(static_cast<int32_t>(lineReport.result));
  if (send(message)) {
    lineReport.pending = false;
  }
}

// {A,seq,mode,phase,distance,filtered}: 10 a second while a mode that drives
// by distance runs. seq as in {L}; the last ping's distance and the median
// the mode decides with, in millimetres. A scan (F21) adds the angle, in
// degrees since it started, and its distance is 0 if no echo came since the
// message before.
void sendMode(uint32_t frames, oc::ModeId mode, const oc::SelfDrive& run) {
  oc::MessageWriter message('A');
  message.field(static_cast<int32_t>((frames / kLineEveryFrames) % 100U));
  message.field(static_cast<int32_t>(mode));
  message.field(static_cast<int32_t>(run.phase()));
  const bool scan = (mode == oc::ModeId::kScan);
  message.field(static_cast<int32_t>(scan ? scanner.readingMm() : ranger.lastDistanceMm()));
  message.field(static_cast<int32_t>(run.distanceMm()));
  if (scan) {
    message.field(static_cast<int32_t>(scanner.angleDeg()));
  }
  if (send(message)) {
    scanner.reported();
  }
}

// {Q,id,failed,untested,left,right}: the self-check's report (F20), just
// before its {Z}. Two sets of CheckPart bits, then the power in percent that
// turned the robot with each track. Returns whether it was sent.
bool sendCheckReport() {
  oc::MessageWriter message('Q');
  message.field(static_cast<int32_t>(checker.id()));
  message.field(static_cast<int32_t>(checker.failed()));
  message.field(static_cast<int32_t>(checker.untested()));
  message.field(static_cast<int32_t>(checker.leftPercent()));
  message.field(static_cast<int32_t>(checker.rightPercent()));
  return send(message);
}

// {Z,id,mode,result}: once, when such a mode ends. result is a ModeResult.
void sendModeReport() {
  if (checkPending) {
    checkPending = !sendCheckReport();
    return;
  }
  if (!modeReport.pending) {
    return;
  }
  oc::MessageWriter message('Z');
  message.field(static_cast<int32_t>(modeReport.id));
  message.field(static_cast<int32_t>(modeReport.mode));
  message.field(static_cast<int32_t>(modeReport.result));
  if (send(message)) {
    modeReport.pending = false;
  }
}

// One frame of the self-check (F20). Kept out of line: inlined into the whole
// frame, it takes 334 bytes more flash (measured 2026-12-30, T8).
__attribute__((noinline)) oc::ModeStep updateCheck(const oc::ModeInput& input, bool driveAllowed) {
  oc::CheckInput parts;
  parts.driveAllowed = driveAllowed;
  parts.batteryOk = (battery.level() == oc::BatteryLevel::kOk) &&
                    (diagnostics.status(oc::EventId::kBatterySensor) == oc::EventStatus::kPassed);
  parts.lines = lineReadings;
  parts.pulledUp = checker.wantsPulledUp() ? oc::line_hw::readPulledUp() : lineReadings;
  const oc::ModeStep step = checker.update(input, parts);
  uint8_t pan = 0U;
  uint8_t tilt = 0U;
  if (checker.camera(pan, tilt)) {
    servoRamp.setTarget(pan, tilt, oc::config::kServoDefaultSpeedDps);
  }
  if (step.result == oc::ModeResult::kChecked) {
    checkPending = true;
    checkOnLed = true;
    checkDoneMs = input.nowMs;
  }
  return step;
}

// The modes that drive by distance (F7, F8), the self-check and the scan. Like a move,
// they ask the safety supervisor for tracks or a stop.
void updateModes(uint32_t nowMs, bool driveAllowed) {
  const bool avoiding = avoider.active();
  const bool checking = checker.active();
  const bool scanning = scanner.active();
  if (avoiding || checking || scanning || follower.active()) {
    oc::ModeInput input;
    input.nowMs = nowMs;
    input.driving = (safety.state() == oc::DriveState::kDriving);
    input.noFloor = safety.noFloor();
    input.headingCdeg = gyro.headingCdeg();
    input.rateCdps = gyro.rateCdps();
    input.gyro = gyroStatusForMotion();
    input.echo = echoArrived;
    input.distanceMm = ranger.lastDistanceMm();
    // Until a failed sensor has healed, its distance can't be used.
    input.ranging = diagnostics.inhibited(oc::kInhibitRanging) ? oc::SignalStatus::kError : distance.status;
    oc::ModeId mode = oc::ModeId::kFollow;
    oc::ModeStep step;
    if (checking) {
      mode = oc::ModeId::kCheck;
      step = updateCheck(input, driveAllowed);
    } else if (avoiding) {
      mode = oc::ModeId::kAvoid;
      step = avoider.update(input);
    } else if (scanning) {
      mode = oc::ModeId::kScan;
      step = scanner.update(input);
    } else {
      step = follower.update(input);
    }
    if (step.drive) {
      safety.drive(step.left, step.right, step.commandMs);
    }
    if (step.stop) {
      safety.stop();
    }
    if (step.result != oc::ModeResult::kNone) {
      modeReport = {true, selfDrive(mode).id(), mode, step.result};
    }
  }
  echoArrived = false;
}

// {C,stored,floor x3,line x3,now x3}: the stored calibration and the three
// readings now, each left, middle, right (T5). stored is 0 if there's none.
void sendCalibration() {
  if (!calibrationWanted) {
    return;
  }
  oc::MessageWriter message('C');
  message.field(static_cast<int32_t>(lineCalibrated ? 1 : 0));
  for (uint16_t value : lineCalibration.floor) {
    message.field(static_cast<int32_t>(value));
  }
  for (uint16_t value : lineCalibration.line) {
    message.field(static_cast<int32_t>(value));
  }
  for (uint16_t value : lineReadings.raw) {
    message.field(static_cast<int32_t>(value));
  }
  if (send(message)) {
    calibrationWanted = false;
  }
}

// Line tracking (F6). Like a move, it asks the safety supervisor for tracks
// or a stop.
void updateLineFollower(uint32_t nowMs) {
  if (lineFollower.active()) {
    oc::LineInput input;
    input.nowMs = nowMs;
    input.driving = (safety.state() == oc::DriveState::kDriving);
    input.headingCdeg = gyro.headingCdeg();
    input.rateCdps = gyro.rateCdps();
    input.gyro = gyroStatusForMotion();
    input.readings = lineReadings;
    const oc::LineStep step = lineFollower.update(input);
    if (step.drive) {
      safety.drive(step.left, step.right, step.commandMs);
    }
    if (step.stop) {
      safety.stop();
    }
    if (step.calibrated) {
      lineCalibration = lineFollower.calibration();
      lineCalibrated = true;
      oc::line_hw::store(lineCalibration);
      calibrationWanted = true;
    }
    if (step.result != oc::LineResult::kNone) {
      lineReport = {true, lineFollower.id(), step.result};
    }
  }
  oc::line_hw::update();
}

// Heading hold (F1): while the robot is told to drive straight, asks the
// safety supervisor for a small correction. The gyro counts only while its
// signal is valid, or briefly a substitute, and not at all while the
// diagnostics table switches heading hold off.
void updateHeadingHold() {
  const oc::SignalStatus status = gyroStatusForMotion();
  oc::HoldInput input;
  // Not while tracking a line, which steers with its own controller.
  input.driving = (safety.state() == oc::DriveState::kDriving) && !lineFollower.active();
  input.left = safety.commandedLeft();
  input.right = safety.commandedRight();
  input.headingCdeg = gyro.headingCdeg();
  input.gyro = status;
  holdOutput = headingHold.update(input);
  safety.setTrim(holdOutput.correctionPermille);
}

oc::LedMode ledMode() {
  if (battery.level() == oc::BatteryLevel::kCritical) {
    return oc::LedMode::kBatteryCritical;
  }
  if (battery.level() == oc::BatteryLevel::kLow) {
    return oc::LedMode::kBatteryLow;
  }
  if (lineFollower.active()) {
    return oc::LedMode::kLineTracking;
  }
  if (avoider.active()) {
    return oc::LedMode::kAvoiding;
  }
  if (follower.active()) {
    return oc::LedMode::kFollowing;
  }
  if (checker.active()) {
    return oc::LedMode::kChecking;
  }
  if (scanner.active()) {
    return oc::LedMode::kScanning;
  }
  if (safety.state() == oc::DriveState::kDriving) {
    return oc::LedMode::kDriving;
  }
  return oc::LedMode::kStandby;
}

void updateLed(uint32_t nowMs) {
  // The self-check's report comes before a low battery's flashing, which it
  // includes, but not before a critical one's or anything new.
  if (modeActive() || (safety.state() == oc::DriveState::kDriving) ||
      ((nowMs - checkDoneMs) >= oc::config::kLedReportMs)) {
    checkOnLed = false;
  }
  const oc::LedMode mode = ledMode();
  const oc::Rgb color = (checkOnLed && (mode != oc::LedMode::kBatteryCritical))
                            ? oc::ledReport(checker.failed(), checker.untested(), nowMs - checkDoneMs)
                            : oc::ledColor(mode, nowMs);
  if (!(color == ledShown)) {
    oc::led_hw::show(color);
    ledShown = color;
  }
}

// Moves the camera one step and releases the servos once they've settled.
void updateServos(uint32_t frames) {
  switch (servoRamp.update(frames)) {
    case oc::ServoRamp::Action::kWrite:
      oc::servos_hw::move(servoRamp.pan(), servoRamp.tilt());
      break;
    case oc::ServoRamp::Action::kRelease:
      oc::servos_hw::release();
      break;
    case oc::ServoRamp::Action::kIdle:
      break;
  }
}

// One frame's work.
void runFrame(uint32_t frames, uint32_t nowMs) {
  while (Serial.available() > 0) {
    handle(parser.feed(static_cast<char>(Serial.read())), nowMs);
  }

  updateIr(nowMs);

  if (modeButton.update(oc::board::modeButtonPressed(), nowMs)) {
    safety.stop();  // S1. The button only ever stops the robot
  }

  if (oc::every(frames, kBatteryEveryFrames, 0U)) {
    const uint16_t adc = oc::board::readBatteryAdc();
    battery.sample(adc);
    diagnostics.report(oc::EventId::kBatterySensor, resultOf(oc::batteryReadingPlausible(adc)));
  }

  const bool driveAllowed = (battery.level() != oc::BatteryLevel::kCritical) &&
                            !diagnostics.inhibited(oc::kInhibitDrive);
  // The gyro, a move and heading hold come before the supervisor sets the
  // motors, so what they ask for applies in the frame it was worked out in.
  updateGyro(frames);
  lineReadings = oc::line_hw::read();
  const bool noFloor = floorWatch.update(lineReadings, lineCalibration);
  // Line tracking has its own, slower rule: it crosses lines, and it is what
  // measures the calibration that this check uses.
  safety.setNoFloor(noFloor && !lineFollower.active());
  updateMover(nowMs);
  updateLineFollower(nowMs);
  updateModes(nowMs, driveAllowed);
  updateHeadingHold();
  lastOutput = safety.update(nowMs, battery.pwmLimit(), driveAllowed);
  oc::board::setMotors(lastOutput.enabled, lastOutput.left, lastOutput.right);
  diagnostics.report(oc::EventId::kLinkTimeout, resultOf(!safety.linkTimedOut()));

  updateUltrasonic(nowMs);
  updateServos(frames);
  if (oc::every(frames, kLedEveryFrames, kLedPhase)) {
    updateLed(nowMs);
  }

  const bool mode = modeActive();
  if (oc::every(frames, mode ? kLineTelemetryEveryFrames : kTelemetryEveryFrames, 0U)) {
    sendTelemetry(nowMs);
  }
  if (oc::every(frames, kHealthEveryFrames, kHealthPhase)) {
    sendHealth();
  }
  if (oc::every(frames, mode ? kLineSensorsEveryFrames : kSensorsEveryFrames, kSensorsPhase)) {
    sendSensors();
  }
  if (mode && oc::every(frames, kLineEveryFrames, kLinePhase)) {
    if (avoider.active()) {
      sendMode(frames, oc::ModeId::kAvoid, avoider);
    } else if (follower.active()) {
      sendMode(frames, oc::ModeId::kFollow, follower);
    } else if (checker.active()) {
      sendMode(frames, oc::ModeId::kCheck, checker);
    } else if (scanner.active()) {
      sendMode(frames, oc::ModeId::kScan, scanner);
    } else {
      sendLine(frames);
    }
  }
  sendMoveReport();
  sendLineReport();
  sendModeReport();
  sendCalibration();
}

}  // namespace

void setup() {
  oc::board::init();
  Serial.begin(9600);  // the stock camera bridge's rate
  battery.sample(oc::board::readBatteryAdc());
  oc::led_hw::begin();
  // F14: jump to the centre; the first frame writes it.
  servoRamp.setTarget(oc::config::kPanCentreDeg, oc::config::kTiltCentreDeg, 0U);
  gyroReady = oc::gyro_hw::begin();  // F13: calibration runs in the first frames
  oc::ultrasonic_hw::begin();
  oc::ir_hw::begin();
  lineCalibrated = oc::line_hw::load(lineCalibration);
  sendVersion();
  wdt_enable(WDTO_250MS);  // S4
}

void loop() {
  wdt_reset();
  const uint32_t startUs = micros();
  if (!frameClock.due(startUs)) {
    return;
  }
  runFrame(frameClock.frames(), millis());
  const uint32_t endUs = micros();
  frameWork.record(startUs, endUs);
  diagnostics.report(oc::EventId::kFrameOverrun,
                     resultOf((endUs - startUs) <= oc::config::kFrameBudgetUs));
}
