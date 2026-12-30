#include <string.h>

#include <string>

#include "check.h"
#include "pairing.h"
#include "usblink.h"

using oc::Pairing;

namespace {

const uint8_t kKey[32] = {1, 2, 3};
const uint8_t kRandom[oc::kRandomSize] = {0xAB, 0xCD};
const char kComputersRandom[] = "00112233445566778899aabbccddeeff";

// Not a real HMAC, but it depends on every byte of the key and the data. The real
// one is checked against the computer's in the emulator (tests/emulator).
bool mix(const uint8_t* key, size_t keySize, const uint8_t* data, size_t size, uint8_t out[32]) {
  uint32_t state = 2166136261U;
  for (size_t round = 0; round < 32U; ++round) {
    for (size_t i = 0; i < keySize; ++i) {
      state = (state ^ key[i]) * 16777619U;
    }
    for (size_t i = 0; i < size; ++i) {
      state = (state ^ data[i]) * 16777619U;
    }
    out[round] = static_cast<uint8_t>(state >> 24U);
  }
  return true;
}

std::string proof(const char* who, const uint8_t* key, const uint8_t* boards) {
  uint8_t computers[oc::kRandomSize];
  oc::fromHex(kComputersRandom, 32U, computers, sizeof computers);
  std::string data(who);
  data.append(reinterpret_cast<const char*>(boards), oc::kRandomSize);
  data.append(reinterpret_cast<const char*>(computers), oc::kRandomSize);
  uint8_t out[32];
  mix(key, 32U, reinterpret_cast<const uint8_t*>(data.data()), data.size(), out);
  char hex[65];
  oc::toHex(out, sizeof out, hex);
  return hex;
}

std::string answer(const std::string& computersProof) { return std::string("A,") + kComputersRandom + "," + computersProof; }

void bothSidesProveThemselves() {  // S11
  Pairing pairing(mix, kKey, sizeof kKey, kRandom);
  char line[Pairing::kLineSize];
  pairing.ask(line);
  CHECK(strcmp(line, "{A,abcd0000000000000000000000000000}\n") == 0);
  CHECK(pairing.check(answer(proof("open-conqueror computer 1", kKey, kRandom)).c_str(), line));
  CHECK(line == "{A,1," + proof("open-conqueror board 1", kKey, kRandom) + "}\n");
}

void refusesEverythingElse() {  // S11
  const uint8_t otherKey[32] = {1, 2, 4};
  const uint8_t earlier[oc::kRandomSize] = {0xAB, 0xCE};
  const std::string right = proof("open-conqueror computer 1", kKey, kRandom);
  std::string changed = right;
  changed[63] = changed[63] == '0' ? '1' : '0';
  const std::string wrong[] = {
      answer(proof("open-conqueror computer 1", otherKey, kRandom)),  // another key
      answer(proof("open-conqueror computer 1", kKey, earlier)),      // recorded from an earlier connection
      answer(proof("open-conqueror board 1", kKey, kRandom)),         // the board's own proof, sent back
      answer(changed), answer(right.substr(1)), answer(right + "0"), "A," + right, "A", "", "V",
      "B" + answer(right).substr(1)};
  for (const std::string& body : wrong) {
    Pairing pairing(mix, kKey, sizeof kKey, kRandom);
    char line[Pairing::kLineSize] = "nothing";
    CHECK(!pairing.check(body.c_str(), line));
    CHECK(strcmp(line, "nothing") == 0);
  }
}

void eachDirectionHasItsOwnKey() {  // S11
  const uint8_t otherRandom[oc::kRandomSize] = {0xAB, 0xCE};
  uint8_t keys[3][oc::kProofSize] = {};
  char line[Pairing::kLineSize];
  Pairing pairing(mix, kKey, sizeof kKey, kRandom);
  CHECK(!pairing.sessionKey(Pairing::Direction::kToBoard, keys[0]));  // nobody has proven anything yet
  CHECK(pairing.check(answer(proof("open-conqueror computer 1", kKey, kRandom)).c_str(), line));
  CHECK(pairing.sessionKey(Pairing::Direction::kToBoard, keys[0]));
  CHECK(pairing.sessionKey(Pairing::Direction::kToComputer, keys[1]));
  char hex[65];
  oc::toHex(keys[0], sizeof keys[0], hex);
  CHECK(proof("open-conqueror to board 1", kKey, kRandom) == hex);
  Pairing later(mix, kKey, sizeof kKey, otherRandom);
  CHECK(later.check(answer(proof("open-conqueror computer 1", kKey, otherRandom)).c_str(), line));
  CHECK(later.sessionKey(Pairing::Direction::kToBoard, keys[2]));
  CHECK(memcmp(keys[0], keys[1], sizeof keys[0]) != 0 && memcmp(keys[0], keys[2], sizeof keys[0]) != 0);
}

void onlyTheFirstTryCounts() {  // S11
  Pairing pairing(mix, kKey, sizeof kKey, kRandom);
  char line[Pairing::kLineSize];
  CHECK(!pairing.check(answer(std::string(64U, '0')).c_str(), line));
  CHECK(!pairing.check(answer(proof("open-conqueror computer 1", kKey, kRandom)).c_str(), line));
}

}  // namespace

void runUnitTests() {
  bothSidesProveThemselves();
  refusesEverythingElse();
  eachDirectionHasItsOwnKey();
  onlyTheFirstTryCounts();
}
