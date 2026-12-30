// Restarts the UNO into its factory bootloader (Optiboot 4.4) without the
// external reset that the bootloader normally waits for, so the camera board
// can flash the UNO over the serial link (D2). See this unit's README.
#ifndef OC_BOOTLOADER_H
#define OC_BOOTLOADER_H

namespace oc {
namespace bootloader {

// True if the chip holds the bootloader this unit knows how to enter.
bool known();

// Resets the chip through the watchdog and enters the bootloader. Never
// returns. The caller makes the robot safe first. If nobody talks to the
// bootloader, it starts the firmware again after about a second.
void enter() __attribute__((noreturn));

}  // namespace bootloader
}  // namespace oc

#endif  // OC_BOOTLOADER_H
