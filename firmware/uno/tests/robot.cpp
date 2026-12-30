#include "robot.h"

#include <Arduino.h>
#include <avr/io.h>
#include <avr/wdt.h>

#include <board.h>
#include <gyro.h>
#include <ir.h>
#include <led.h>
#include <line.h>
#include <servos.h>
#include <ultrasonic.h>

#include <cmath>
#include <deque>

void setup();
void loop();

SimulatedRobot robot;
SimulatedSerial Serial;

uint8_t PORTB = 0U;
uint8_t DDRB = 0U;
uint8_t PORTD = 0U;
uint8_t DDRD = 0U;
uint8_t PIND = 0U;
uint8_t TCCR0A = 0x03U;  // the Arduino core starts Timer0 in fast PWM mode
uint8_t OCR0A = 0U;
uint8_t OCR0B = 0U;

namespace {

// docs/hardware/pin-map.md, written out again here on purpose: if board.cpp
// and this file disagree, a test fails.
const uint8_t kModeButton = 2U;    // D2 to D7 are bits 2 to 7 of port D
const uint8_t kStandby = 3U;
const uint8_t kPwmRight = 5U;      // Timer0's output B
const uint8_t kPwmLeft = 6U;       // Timer0's output A
const uint8_t kForwardRight = 7U;
const uint8_t kForwardLeft = 0U;   // D8 is bit 0 of port B
const uint8_t kBatteryChannel = 3U;

const uint32_t kStepUs = 1000U;
const int kTransmitBuffer = 63;            // the Arduino core's 64 bytes hold 63
const double kBytesPerUs = 960.0 / 1.0e6;  // 9600 baud

double transmitting = 0.0;  // bytes in the transmit buffer
std::deque<char> toRobot;
std::string repeated;
uint32_t sendAgainUs = 0U;
uint32_t watchdogFedUs = 0U;
double turnDps = 0.0;
bool pinged = false;
std::vector<uint16_t> irPulses;

bool isSet(uint8_t reg, uint8_t bit) { return ((reg >> bit) & 1U) != 0U; }

bool driverOn() { return isSet(DDRD, kStandby) && isSet(PORTD, kStandby); }

// The level of a PWM pin, 0 to 255. In fast PWM the timer never gives 0: its
// shortest pulse is one step in 256 (ATmega328P datasheet, "Fast PWM Mode").
int pwmOf(uint8_t pin, uint8_t timerOutput, uint8_t compare) {
  if (!isSet(DDRD, pin)) {
    return 0;  // the driver's pull-downs keep it off
  }
  if (isSet(TCCR0A, timerOutput)) {
    return (compare == 0U) ? 1 : compare;
  }
  return isSet(PORTD, pin) ? 255 : 0;
}

void lookAtMotors() {
  const int tracks[2] = {robot.left(), robot.right()};
  for (int pwm : tracks) {
    if (pwm != 0) {
      robot.everPowered = true;
      robot.highestVolts = std::fmax(robot.highestVolts, (std::abs(pwm) * robot.batteryVolts) / 255.0);
    }
  }
}

// The MODE button has a pull-up and reads low when pressed.
void setButtonPin() {
  PIND = static_cast<uint8_t>(robot.modeButton ? 0U : _BV(kModeButton));
}

// How fast a track pulls: nothing below a threshold. The numbers here are
// guesses, near what 40% does on our table.
double pull(int pwm) {
  const double size = std::fabs(static_cast<double>(pwm)) - 30.0;
  return (size <= 0.0) ? 0.0 : ((pwm < 0) ? -size : size);
}

// Moves time on, and turns the robot by the difference between its tracks.
void advance(uint32_t us) {
  double dps = (pull(robot.right()) - pull(robot.left())) * 0.75;
  if (!robot.stopped()) {
    dps += robot.driftDps;
  }
  turnDps += ((robot.held ? 0.0 : dps) - turnDps) * std::fmin(1.0, static_cast<double>(us) / 50000.0);
  robot.headingDeg += (turnDps * us) / 1.0e6;
  robot.nowUs += us;
  transmitting = std::fmax(0.0, transmitting - (kBytesPerUs * us));
  if (robot.watchdogOn && ((robot.nowUs - watchdogFedUs) > 250000U)) {
    robot.watchdogBit = true;
  }
}

}  // namespace

// --- The robot, as the tests use it ---

void SimulatedRobot::powerOn() {
  setButtonPin();
  setup();
  lookAtMotors();
}

void SimulatedRobot::run(uint32_t ms) {
  const uint32_t startUs = nowUs;
  while ((nowUs - startUs) < (ms * 1000U)) {
    if (!repeated.empty() && (static_cast<int32_t>(nowUs - sendAgainUs) >= 0)) {
      send(repeated);
      sendAgainUs = nowUs + 100000U;
    }
    setButtonPin();
    loop();
    lookAtMotors();
    advance(kStepUs);
  }
}

void SimulatedRobot::send(const std::string& bytes) { toRobot.insert(toRobot.end(), bytes.begin(), bytes.end()); }

void SimulatedRobot::keepSending(const std::string& message) {
  repeated = message;
  sendAgainUs = nowUs;
}

void SimulatedRobot::pressKey(uint8_t command) {
  const uint8_t bytes[4] = {0x00U, 0xFFU, command, static_cast<uint8_t>(command ^ 0xFFU)};
  irPulses.assign(1U, 9000U);
  irPulses.push_back(4500U);
  for (uint8_t byte : bytes) {
    for (int bit = 0; bit < 8; ++bit) {
      irPulses.push_back(562U);
      irPulses.push_back((((byte >> bit) & 1) != 0) ? static_cast<uint16_t>(1687U) : static_cast<uint16_t>(562U));
    }
  }
  irPulses.push_back(562U);
}

void SimulatedRobot::repeatKey() {
  irPulses.assign(1U, 9000U);
  irPulses.push_back(2250U);
  irPulses.push_back(562U);
}

int SimulatedRobot::left() const {
  const int pwm = pwmOf(kPwmLeft, COM0A1, OCR0A);
  return !(driverOn() && isSet(DDRB, kForwardLeft)) ? 0 : (isSet(PORTB, kForwardLeft) ? pwm : -pwm);
}
int SimulatedRobot::right() const {
  const int pwm = pwmOf(kPwmRight, COM0B1, OCR0B);
  return !(driverOn() && isSet(DDRD, kForwardRight)) ? 0 : (isSet(PORTD, kForwardRight) ? pwm : -pwm);
}
bool SimulatedRobot::standby() const { return !driverOn(); }

std::vector<std::string> SimulatedRobot::messages(const std::string& start) const {
  std::vector<std::string> found;
  size_t from = fromRobot.find('{');
  while (from != std::string::npos) {
    const size_t to = fromRobot.find('}', from);
    if (to == std::string::npos) {
      break;
    }
    const std::string body = fromRobot.substr(from + 1U, to - from - 1U);
    if (body.compare(0U, start.size(), start) == 0) {
      found.push_back(body);
    }
    from = fromRobot.find('{', to);
  }
  return found;
}

// --- The Arduino core and the watchdog ---

uint32_t millis() { return robot.nowUs / 1000U; }
uint32_t micros() { return robot.nowUs; }

void SimulatedSerial::begin(uint32_t) {}
int SimulatedSerial::available() { return static_cast<int>(toRobot.size()); }
int SimulatedSerial::read() {
  if (toRobot.empty()) {
    return -1;
  }
  const char c = toRobot.front();
  toRobot.pop_front();
  return static_cast<uint8_t>(c);
}
int SimulatedSerial::availableForWrite() { return kTransmitBuffer - static_cast<int>(std::ceil(transmitting)); }
size_t SimulatedSerial::write(char c) {
  if (availableForWrite() < 1) {
    ++robot.waitedForSerial;  // the real one waits here until there's room
  }
  transmitting += 1.0;
  robot.fromRobot.push_back(c);
  return 1U;
}
size_t SimulatedSerial::write(const char* data, size_t length) {
  for (size_t i = 0U; i < length; ++i) {
    write(data[i]);
  }
  return length;
}
void SimulatedSerial::flush() { transmitting = 0.0; }

void wdt_enable(int) {
  robot.watchdogOn = true;
  watchdogFedUs = robot.nowUs;
}
void wdt_reset() { watchdogFedUs = robot.nowUs; }

// --- The units' hardware code: what each *_hw.cpp does on the real robot ---

namespace oc {

namespace board {
uint16_t readAdc(uint8_t channel) {
  if (channel != kBatteryChannel) {
    return 0U;
  }
  // 10 kOhm over 1.5 kOhm, against 5 V.
  return static_cast<uint16_t>(
      (robot.batteryAdc >= 0) ? robot.batteryAdc : static_cast<int>(((robot.batteryVolts * 1.5) / 11.5) * (1023.0 / 5.0)));
}
}  // namespace board

namespace gyro_hw {
bool begin() { return robot.gyroAnswers; }
bool readZ(int16_t& raw) {
  ++robot.gyroReads;
  if (robot.gyroHangsMs > 0U) {
    advance(robot.gyroHangsMs * 1000U);
  }
  raw = static_cast<int16_t>((turnDps * kGyroRawPerDps) + 40.0);  // a real one doesn't read 0 at rest
  return robot.gyroAnswers;
}
}  // namespace gyro_hw

namespace ultrasonic_hw {
void begin() {}
void trigger() { pinged = true; }
bool takeEcho(uint32_t& widthUs) {
  const bool arrived = pinged && robot.echoes;
  pinged = false;
  widthUs = 5831U;  // 1 m
  return arrived;
}
}  // namespace ultrasonic_hw

namespace ir_hw {
void begin() {}
bool takeFrame(uint16_t* widthsUs, uint8_t& count) {
  if (irPulses.empty()) {
    return false;
  }
  count = static_cast<uint8_t>(irPulses.size());
  for (size_t i = 0U; i < irPulses.size(); ++i) {
    widthsUs[i] = irPulses[i];
  }
  irPulses.clear();
  return true;
}
}  // namespace ir_hw

namespace led_hw {
void begin() {}
void show(const Rgb& color) {
  robot.red = color.red;
  robot.green = color.green;
  robot.blue = color.blue;
}
}  // namespace led_hw

namespace servos_hw {
void move(uint8_t panDeg, uint8_t tiltDeg) {
  robot.pan = panDeg;
  robot.tilt = tiltDeg;
  robot.servosReleased = false;
}
void release() { robot.servosReleased = true; }
}  // namespace servos_hw

namespace line_hw {
LineReadings read() {
  // The line runs straight ahead, so turning moves it to the other sensors.
  LineReadings readings = {{200U, 200U, 200U}};
  for (int i = 0; i < 3; ++i) {
    const double sensorDeg = robot.headingDeg + (12.0 * (1 - i));  // left, middle, right
    if (robot.lineOnFloor && (std::fabs(sensorDeg) < 8.0)) {
      readings.raw[i] = 800U;
    }
  }
  return readings;
}
LineReadings readPulledUp() { return read(); }  // plugged in, on a floor
bool load(LineCalibration&) { return false; }  // a robot that was never calibrated
void store(const LineCalibration&) { ++robot.calibrationsStored; }
void update() {}
}  // namespace line_hw

}  // namespace oc
