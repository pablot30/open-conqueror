#include "bootloader.h"

#include <avr/interrupt.h>
#include <avr/io.h>
#include <avr/pgmspace.h>
#include <avr/wdt.h>
#include <stdint.h>

namespace {

// Optiboot 4.4 starts at 0x7E00 by reading the reset cause, and starts the
// firmware unless the reset was external. That check takes 10 bytes:
//   eor r1,r1 / in r24,MCUSR / out MCUSR,r1 / sbrs r24,1 / rcall appStart
// The jump goes to the instruction after it.
const uint16_t kLastOfCheck = 0x7E08U;
const uint16_t kRcallAppStart = 0xD0F0U;
#define OC_BOOTLOADER_AFTER_CHECK "0x7E0A"
const uint16_t kVersionAddress = 0x7FFEU;
const uint16_t kVersion = 0x0404U;  // 4.4

// Survives a reset, because .noinit isn't cleared at startup. After power-on
// it holds chance values. A false match does no harm: the bootloader waits for
// about a second and starts the firmware.
const uint16_t kRequested = 0xB007U;
uint16_t request __attribute__((section(".noinit")));

}  // namespace

// Runs in .init3: after a reset, before any of the firmware's own setup, so
// every pin is still an input and the motor driver is in standby (SG3). The
// stack is set and r1 is zero, which is all the bootloader needs.
extern "C" void ocEnterBootloaderIfRequested() __attribute__((naked, used, section(".init3")));
extern "C" void ocEnterBootloaderIfRequested() {
  if (request == kRequested) {
    request = 0U;
    __asm__ __volatile__("jmp " OC_BOOTLOADER_AFTER_CHECK);
  }
}

namespace oc {
namespace bootloader {

// The version, and the instruction just before the one we jump to. Another
// bootloader, or another build of this one, differs in at least one of them.
bool known() {
  return (pgm_read_word(kVersionAddress) == kVersion) && (pgm_read_word(kLastOfCheck) == kRcallAppStart);
}

void enter() {
  cli();
  request = kRequested;
  // A real reset, not a jump from here: it puts every pin and timer back to
  // its reset state before the bootloader runs.
  wdt_enable(WDTO_15MS);
  for (;;) {
  }
}

}  // namespace bootloader
}  // namespace oc
