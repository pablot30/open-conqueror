// Carries messages between the paired computer and the UNO, and stops the robot
// when the computer goes away. No hardware in it.
//
// On the network every message carries a proof, so nobody can add, change, repeat
// or leave one out without ending the connection:
//
//   {<tag>,B,<beat>,<late>}   board: 10 times a second, how many so far, and how
//                             many of the computer's messages came too late
//   {<tag>,U,<message>}       board: a message from the UNO, without its braces
//   {<tag>,<beat>,<message>}  computer: a message for the UNO, and the last beat
//                             it heard. An empty message answers a beat
//
// The tag is the first 8 bytes, in hexadecimal, of the HMAC-SHA256 of the
// message's number in its direction, from 0 as 8 bytes with the highest first,
// and everything after the tag's comma.
#ifndef OC_BRIDGE_H
#define OC_BRIDGE_H

#include <stddef.h>
#include <stdint.h>

#include "pairing.h"
#include "usblink.h"

namespace oc {

// Where the messages go. The board's version drives a socket and a UART.
class BridgePort {
 public:
  virtual ~BridgePort() = default;
  // Both take the whole text or nothing, and return false if there's no room now.
  virtual bool toComputer(const char* text, size_t length) = 0;
  virtual bool toUno(const char* text, size_t length) = 0;
  // Brakes the robot. Goes out even when toUno() has no room.
  virtual void stopRobot() = 0;
};

class Bridge {
 public:
  static const uint32_t kBeatMs = 100U;
  // Older commands aren't worth obeying: the robot has stopped by itself after
  // 300 ms (S3), and someone may have held them back on purpose.
  static const uint32_t kFreshMs = 400U;
  static const uint32_t kSilenceMs = 1000U;  // then the computer counts as gone
  static const size_t kMaxMessage = 94U;     // as conq's own limit, without braces

  // The two keys are new for each connection (Pairing::sessionKey()).
  Bridge(HmacSha256 hmac, const uint8_t toBoard[kProofSize], const uint8_t toComputer[kProofSize], BridgePort& port,
         uint32_t nowMs);
  // Whatever ends the connection, the robot stops.
  ~Bridge();
  Bridge(const Bridge&) = delete;
  Bridge& operator=(const Bridge&) = delete;

  void fromComputer(uint8_t byte, uint32_t nowMs);
  void fromUno(uint8_t byte);
  // Call it at least every 20 ms. False once the connection is over: the computer
  // went silent, or a message's proof was wrong.
  bool update(uint32_t nowMs);

 private:
  static const uint32_t kBeatsKept = 8U;
  static const size_t kTagHex = 16U;

  bool tag(const uint8_t* key, uint64_t number, const char* text, char out[kTagHex + 1U]) const;
  bool send(const char* text);
  void beat(uint32_t nowMs);
  void deliver(const char* text, uint32_t nowMs);
  bool isFresh(uint32_t beat, uint32_t nowMs) const;

  HmacSha256 hmac_;
  BridgePort& port_;
  uint8_t toBoard_[kProofSize];
  uint8_t toComputer_[kProofSize];
  uint64_t received_ = 0U;
  uint64_t sent_ = 0U;
  uint32_t beats_ = 0U;
  uint32_t beatAtMs_[kBeatsKept] = {};
  uint32_t lastBeatMs_ = 0U;
  uint32_t heardMs_;
  uint32_t late_ = 0U;
  bool over_ = false;
  MessageReader computer_;
  MessageReader uno_;
};

}  // namespace oc

#endif
