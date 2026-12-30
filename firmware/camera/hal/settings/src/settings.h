// What the board remembers without power: the Wi-Fi password, the keys and the
// installed update's number. It's in the flash's NVS partition, not encrypted:
// whoever holds the board and a USB cable can read it.
#ifndef OC_SETTINGS_H
#define OC_SETTINGS_H

#include "usblink.h"

namespace oc {
namespace settings {

bool begin();

// False, with the output all zeros, if there's nothing stored.
bool loadWifi(WifiSettings* out);
bool saveWifi(const WifiSettings& wifi);
bool loadKeys(Keys* out);
// New keys start again from update number 0, since the old numbers came with the old keys.
bool saveKeys(const Keys& keys);

uint32_t installedNumber();
// The number of the version on trial, which counts only once it may stay.
bool saveTrialNumber(uint32_t number);
bool keepTrialNumber();

}  // namespace settings
}  // namespace oc

#endif
