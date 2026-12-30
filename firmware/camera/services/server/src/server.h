// Lets one paired computer at a time talk to the board over the network, send it
// updates, and talk to the robot's UNO. It listens on one TCP port and says nothing useful to anyone who
// can't prove they hold the key.
#ifndef OC_SERVER_H
#define OC_SERVER_H

#include <stddef.h>

#include "usblink.h"

namespace oc {
namespace server {

const uint16_t kPort = 7310U;

// Answers requests that only read. False if this one isn't for the network.
typedef bool (*Answer)(Request request, char* out, size_t size);

// Starts its own task.
bool begin(Answer answer);
// True once a paired computer has reached this version since it started.
bool reached();

}  // namespace server
}  // namespace oc

#endif
