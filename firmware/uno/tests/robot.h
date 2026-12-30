// The simulated robot that the whole-firmware tests run uno.ino on.
#ifndef OC_TESTS_ROBOT_H
#define OC_TESTS_ROBOT_H

#include <stdint.h>

#include <string>
#include <vector>

// The remote's keys, as recorded on our robot on 2026-11-15 (the command byte).
const uint8_t kKeyUp = 0x46U;
const uint8_t kKeyOk = 0x40U;
const uint8_t kKeyOne = 0x16U;

struct SimulatedRobot {
  // --- What a test can do to it ---
  void powerOn();                       // runs setup()
  void run(uint32_t ms);                // runs loop() for this long
  void send(const std::string& bytes);  // from the computer
  // Sends the same message every 100 ms, as conq does, until told otherwise.
  // Empty: the computer goes quiet.
  void keepSending(const std::string& message);
  void pressKey(uint8_t command);       // one full frame from the IR remote
  void repeatKey();                     // the code a held key sends about every 108 ms

  bool modeButton = false;       // held down
  double batteryVolts = 7.4;     // at Vin
  int batteryAdc = -1;           // 0 or more: this raw reading instead, for a broken sensor
  bool gyroAnswers = true;
  uint32_t gyroHangsMs = 0U;     // each gyro read takes this long
  bool echoes = true;
  bool held = false;             // the tracks can't turn it
  double driftDps = 0.0;         // it pulls to the left while it drives
  bool knownBootloader = true;   // the chip holds the factory bootloader
  bool lineOnFloor = true;       // under the robot, straight ahead at power-on

  // --- What a test can see ---
  // Each track's PWM, -255 to 255, positive forward: what the motor driver
  // gets from its pins (docs/hardware/pin-map.md). 0 in standby.
  int left() const;
  int right() const;
  bool stopped() const { return (left() == 0) && (right() == 0); }
  bool standby() const;          // the driver is off, so the motors coast
  // The messages received since power-on or the last clear() that start with
  // this, without their braces.
  std::vector<std::string> messages(const std::string& start) const;
  void clear() { fromRobot.clear(); }

  uint32_t nowUs = 0U;
  double headingDeg = 0.0;       // since power-on, positive left
  bool everPowered = false;      // a motor got power at any moment
  double highestVolts = 0.0;     // the highest average voltage a motor got
  bool watchdogOn = false;
  bool watchdogBit = false;      // the UNO would have reset
  uint32_t waitedForSerial = 0U; // bytes written that didn't fit the transmit buffer
  uint32_t gyroReads = 0U;
  int pan = -1;                  // the last camera angles; -1: never moved
  int tilt = -1;
  bool servosReleased = false;
  uint8_t red = 0U;
  uint8_t green = 0U;
  uint8_t blue = 0U;
  int calibrationsStored = 0;
  std::string fromRobot;         // every byte
};

// Thrown when the firmware restarts into the bootloader, since that never returns.
struct EnteredBootloader {};

extern SimulatedRobot robot;

#endif  // OC_TESTS_ROBOT_H
