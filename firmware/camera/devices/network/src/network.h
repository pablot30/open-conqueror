// The board's place on the network: it joins a Wi-Fi network with a password, and
// joins again whenever it's lost.
#ifndef OC_NETWORK_H
#define OC_NETWORK_H

#include <stddef.h>

#include "usblink.h"

namespace oc {
namespace network {

enum class State : int { kOff = 0, kJoining = 1, kJoined = 2 };

bool begin();
// Joins this network from now on. An empty name turns Wi-Fi off.
bool join(const WifiSettings& wifi);
// Writes {N,state,address,signal,reason}: the signal in dBm, 0 if not joined, and
// ESP-IDF's reason for the last time the network was lost or refused us.
bool format(char* out, size_t size);

}  // namespace network
}  // namespace oc

#endif
