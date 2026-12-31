// MPU6050 access over I2C. Register addresses and values are from
// InvenSense's public MPU-6000/MPU-6050 register map, revision 4.2.
//
// Our own small I2C driver, for the one thing we use the bus for. Arduino's
// Wire library costs about 2 KB of flash and 216 bytes of RAM more, for
// features we don't use (#139). The bus steps and status codes are from the
// ATmega328P datasheet, "2-wire Serial Interface", master modes.
//
// A read waits for the bus, because the heading needs this frame's rate and
// not the last one's. kTransferBudgetUs limits the whole wait (T2).
#include <Arduino.h>

#include "gyro.h"

namespace oc {
namespace gyro_hw {

namespace {

const uint8_t kAddress = 0x68U;      // AD0 low
const uint8_t kRegGyroConfig = 0x1BU;
const uint8_t kRegConfig = 0x1AU;    // digital low-pass filter
const uint8_t kRegGyroZHigh = 0x47U;
const uint8_t kRegPowerMgmt1 = 0x6BU;
const uint8_t kRegWhoAmI = 0x75U;
const uint8_t kWhoAmI = 0x68U;

// The longest a whole transfer may take before we give up. At 400 kHz a read
// of two bytes takes about 0.13 ms.
const uint16_t kTransferBudgetUs = 1000U;
const uint8_t kBitRate = 12U;  // 16 MHz / (16 + 2 x 12) = 400 kHz

const uint8_t kSda = _BV(4);  // PC4, A4
const uint8_t kScl = _BV(5);  // PC5, A5

// The bus status after a step that went as it should.
const uint8_t kStarted = 0x08U;
const uint8_t kStartedAgain = 0x10U;
const uint8_t kWriteAddressAcked = 0x18U;
const uint8_t kByteAcked = 0x28U;
const uint8_t kReadAddressAcked = 0x40U;
const uint8_t kReceivedAcked = 0x50U;
const uint8_t kReceivedLast = 0x58U;

uint16_t startedUs = 0U;  // when this transfer began

bool outOfTime() {
  return static_cast<uint16_t>(static_cast<uint16_t>(micros()) - startedUs) > kTransferBudgetUs;
}

// Frees the bus. If the UNO resets in the middle of a read, the gyro can be
// left holding the data line low, waiting for clock pulses. Up to nine let it
// finish its byte, and a stop ends the transfer. The lines are only ever
// pulled low or let go, never driven high. Leaves the I2C hardware off.
void freeBus() {
  TWCR = 0U;
  DDRC = static_cast<uint8_t>(DDRC & ~(kSda | kScl));
  PORTC = static_cast<uint8_t>(PORTC & ~(kSda | kScl));
  for (uint8_t pulse = 0U; (pulse < 9U) && ((PINC & kSda) == 0U); ++pulse) {
    DDRC = static_cast<uint8_t>(DDRC | kScl);
    delayMicroseconds(5U);
    DDRC = static_cast<uint8_t>(DDRC & ~kScl);
    delayMicroseconds(5U);
  }
  // A stop: the data line rises while the clock is high.
  DDRC = static_cast<uint8_t>(DDRC | kSda);
  delayMicroseconds(5U);
  DDRC = static_cast<uint8_t>(DDRC & ~kSda);
  PORTC = static_cast<uint8_t>(PORTC | kSda | kScl);  // the UNO's pull-ups, as well as the module's
  delayMicroseconds(5U);
}

// Runs one step on the bus and says whether it ended in the expected status.
bool step(uint8_t control, uint8_t expected) {
  TWCR = static_cast<uint8_t>(_BV(TWINT) | _BV(TWEN) | control);
  while ((TWCR & _BV(TWINT)) == 0U) {
    if (outOfTime()) {
      return false;
    }
  }
  return (TWSR & 0xF8U) == expected;
}

bool sendByte(uint8_t value, uint8_t expected) {
  TWDR = value;
  return step(0U, expected);
}

// Starts a transfer and points the gyro at a register.
bool openRegister(uint8_t reg) {
  startedUs = static_cast<uint16_t>(micros());
  return step(_BV(TWSTA), kStarted) && sendByte(static_cast<uint8_t>(kAddress << 1U), kWriteAddressAcked) &&
         sendByte(reg, kByteAcked);
}

// Ends a transfer, also one that failed. If the bus is stuck, frees it, so
// the next transfer starts clean.
void close() {
  TWCR = static_cast<uint8_t>(_BV(TWINT) | _BV(TWEN) | _BV(TWSTO));
  while ((TWCR & _BV(TWSTO)) != 0U) {
    if (outOfTime()) {
      freeBus();
      return;
    }
  }
}

bool writeRegister(uint8_t reg, uint8_t value) {
  const bool ok = openRegister(reg) && sendByte(value, kByteAcked);
  close();
  return ok;
}

bool readRegisters(uint8_t reg, uint8_t* data, uint8_t count) {
  bool ok = openRegister(reg) && step(_BV(TWSTA), kStartedAgain) &&
            sendByte(static_cast<uint8_t>((kAddress << 1U) | 1U), kReadAddressAcked);
  for (uint8_t i = 0U; ok && (i < count); ++i) {
    const bool last = (i + 1U) == count;  // the last byte is not acknowledged, which ends the read
    ok = last ? step(0U, kReceivedLast) : step(_BV(TWEA), kReceivedAcked);
    data[i] = TWDR;
  }
  close();
  return ok;
}

}  // namespace

bool begin() {
  freeBus();
  TWSR = 0U;  // prescaler 1
  TWBR = kBitRate;
  uint8_t id = 0U;
  if (!readRegisters(kRegWhoAmI, &id, 1U) || (id != kWhoAmI)) {
    return false;
  }
  // Wake up with the X gyro's clock, the datasheet's recommended source;
  // a 44 Hz low-pass filter; +-250 degrees/s.
  return writeRegister(kRegPowerMgmt1, 0x01U) && writeRegister(kRegConfig, 0x03U) &&
         writeRegister(kRegGyroConfig, 0x00U);
}

bool readZ(int16_t& raw) {
  uint8_t data[2] = {0U, 0U};
  if (!readRegisters(kRegGyroZHigh, data, 2U)) {
    return false;
  }
  raw = static_cast<int16_t>((static_cast<uint16_t>(data[0]) << 8) | data[1]);
  return true;
}

}  // namespace gyro_hw
}  // namespace oc
