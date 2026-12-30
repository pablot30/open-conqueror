#include <string.h>

#include <string>
#include <vector>

#include "bridge.h"
#include "check.h"

using oc::Bridge;

namespace {

const uint8_t kToBoard[oc::kProofSize] = {1};
const uint8_t kToComputer[oc::kProofSize] = {2};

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

std::string sealed(const uint8_t* key, uint8_t number, const std::string& text) {
  const std::string data = std::string(7U, '\0') + static_cast<char>(number) + text;
  uint8_t proof[32];
  char hex[17];
  mix(key, 32U, reinterpret_cast<const uint8_t*>(data.data()), data.size(), proof);
  oc::toHex(proof, 8U, hex);
  return "{" + std::string(hex) + "," + text + "}";
}

struct Port : oc::BridgePort {
  bool toComputer(const char* text, size_t length) override {
    if (networkFull) {
      return false;
    }
    // Checks every message as the computer does, and keeps what's inside.
    const std::string line(text, length);
    const std::string inside = line.substr(18U, length - 19U);
    CHECK(line == sealed(kToComputer, static_cast<uint8_t>(computer.size()), inside));
    computer.push_back(inside);
    return true;
  }
  bool toUno(const char* text, size_t length) override {
    if (!unoBusy) {
      uno += std::string(text, length);
    }
    return !unoBusy;
  }
  void stopRobot() override { uno += "STOP"; }

  bool networkFull = false;
  bool unoBusy = false;
  std::vector<std::string> computer;
  std::string uno;
};

// A bridge, and the computer at the other end.
struct Connection {
  explicit Connection(Port& p) : port(p) {}

  Port& port;
  uint32_t now = 0xFFFFFF00U;  // the clock wraps round during the tests
  uint8_t number = 0U;
  uint32_t beat = 1U;
  Bridge bridge{mix, kToBoard, kToComputer, port, now};

  bool raw(const std::string& bytes) {
    for (char c : bytes) {
      bridge.fromComputer(static_cast<uint8_t>(c), now);
    }
    return bridge.update(now);
  }
  bool say(const std::string& message) {
    return raw(sealed(kToBoard, number++, std::to_string(beat) + "," + message));
  }
  void unoSays(const std::string& bytes) {
    for (char c : bytes) {
      bridge.fromUno(static_cast<uint8_t>(c));
    }
  }
  // The computer hears every beat, and answers it unless it's silent.
  bool run(uint32_t ms, bool answers) {
    bool on = true;
    for (uint32_t t = 0U; t < ms && on; t += 20U) {
      now += 20U;
      const size_t before = port.computer.size();
      on = bridge.update(now);
      if (answers && port.computer.size() > before) {
        ++beat;
        on = say("");
      }
    }
    return on;
  }
};

void carriesMessagesBothWays() {  // F18
  Port port;
  Connection c(port);
  CHECK(c.port.computer.size() == 1U && c.port.computer[0] == "B,1,0");
  CHECK(c.say("D,0,0") && c.say("D,50,-50"));
  CHECK(c.port.uno == "{D,0,0}{D,50,-50}");
  c.unoSays("noise{T,1,0,0,0,7400,0}\n{V,0.2.0,");
  c.unoSays("abc,15}");
  CHECK(c.port.computer.size() == 3U && c.port.computer[1] == "U,T,1,0,0,0,7400,0" &&
        c.port.computer[2] == "U,V,0.2.0,abc,15");
  CHECK(c.run(5000U, true));
  CHECK(c.port.computer.back() == "B,51,0");
  CHECK(c.port.uno == "{D,0,0}{D,50,-50}");
}

void aWrongProofEndsItAndStopsTheRobot() {  // S11, S3
  const std::string right = sealed(kToBoard, 1U, "1,D,50,50");
  std::string changed = right;
  changed[changed.size() - 2U] = '9';
  std::string otherBeat = right;
  otherBeat[18] = '2';
  const std::string wrong[] = {
      changed, otherBeat,
      sealed(kToBoard, 0U, "1,D,0,0"),        // sent again
      sealed(kToBoard, 2U, "1,D,50,50"),      // the one before is missing
      sealed(kToComputer, 1U, "1,D,50,50"),   // the board's own key, so sent back to it
      "{D,50,50}", "{S}", "{}", "{F}", "{" + std::string(300U, 'x') + "}"};
  for (const std::string& bytes : wrong) {
    Port port;
    {
      Connection c(port);
      CHECK(c.say("D,0,0"));
      CHECK(!c.raw(bytes));
      CHECK(!c.raw(right));  // and nothing after it counts
      CHECK(port.uno == "{D,0,0}");
    }
    CHECK(port.uno == "{D,0,0}STOP");
  }
}

void lateCommandsAreDropped() {  // S3, S11: held back by the network, or by someone on it
  Port port;
  Connection c(port);
  CHECK(c.run(300U, true));
  const uint32_t old = c.beat;
  CHECK(c.run(Bridge::kFreshMs, true));
  CHECK(c.say("D,20,20") && c.port.uno == "{D,20,20}");
  const uint32_t newest = c.beat;
  c.beat = old;
  CHECK(c.say("D,50,50") && c.port.uno == "{D,20,20}{D,50,50}");  // just in time
  c.now += 20U;
  CHECK(c.say("D,50,50") && c.say("V"));
  CHECK(c.port.uno == "{D,20,20}{D,50,50}");
  CHECK(c.say("S") && c.port.uno == "{D,20,20}{D,50,50}STOP");  // a stop is never too late
  c.beat = newest;
  c.port.computer.clear();
  c.beat = newest + 1U;  // a beat that wasn't sent yet
  CHECK(c.say("D,50,50"));
  c.beat = 0U;
  CHECK(c.say("D,50,50"));
  CHECK(c.port.uno == "{D,20,20}{D,50,50}STOP");
}

void silenceEndsIt() {  // S3
  Port port;
  Connection c(port);
  CHECK(c.run(2000U, true));
  CHECK(c.run(Bridge::kSilenceMs - 100U, false));
  CHECK(!c.run(200U, false));
}

void oldAnswersDontKeepItAlive() {  // S3, S11
  Port port;
  Connection c(port);
  CHECK(c.run(500U, true));
  bool on = true;
  for (int i = 0; i < 100 && on; ++i) {
    c.now += 20U;
    on = c.say("");  // always the same old beat
  }
  CHECK(!on);
}

void aFullLineLosesWholeMessages() {
  Port port;
  Connection c(port);
  c.port.unoBusy = true;
  CHECK(c.say("D,50,50") && c.port.uno.empty());
  CHECK(c.say("S") && c.port.uno == "STOP");
  c.port.networkFull = true;
  c.unoSays("{T,1}");
  CHECK(c.run(300U, false));
  c.port.networkFull = false;
  c.unoSays("{T,2}");
  CHECK(c.run(100U, true));  // the port checks that the numbers still match
  CHECK(c.port.computer.size() == 3U && c.port.computer[1] == "U,T,2" && c.port.computer[2] == "B,2,1");
}

void refusesWhatTheUnoShouldNotGet() {
  Port port;
  Connection c(port);
  CHECK(c.say("U,328") && c.port.uno.empty());  // its bootloader, on the same line
  CHECK(c.say(std::string(Bridge::kMaxMessage, 'x')) && c.port.uno.size() == Bridge::kMaxMessage + 2U);
  const std::string wrong[] = {std::string(Bridge::kMaxMessage + 1U, 'x'), "D,\x1b[2J", std::string("D\n")};
  for (const std::string& message : wrong) {
    Port another;
    Connection other(another);
    CHECK(!other.say(message) && other.port.uno.empty());
  }
  Port third;
  Connection noBeat(third);
  CHECK(!noBeat.raw(sealed(kToBoard, 0U, "D,1,1")));
  c.port.computer.clear();
  c.unoSays("{\x1b[2J}{}");
  CHECK(c.port.computer.empty());
}

}  // namespace

void runUnitTests() {
  carriesMessagesBothWays();
  aWrongProofEndsItAndStopsTheRobot();
  lateCommandsAreDropped();
  silenceEndsIt();
  oldAnswersDontKeepItAlive();
  aFullLineLosesWholeMessages();
  refusesWhatTheUnoShouldNotGet();
}
