#include <string.h>

#include <string>

#include "check.h"
#include "usblink.h"

using oc::MessageReader;
using oc::Request;

namespace {

// Pushes text and returns what the last complete message asks for, or
// kUnknown if there was none.
Request ask(MessageReader& reader, const char* text) {
  Request last = Request::kUnknown;
  for (const char* p = text; *p != '\0'; ++p) {
    if (reader.push(static_cast<uint8_t>(*p))) {
      last = oc::requestIn(reader.body());
    }
  }
  return last;
}

void readsEachRequest() {
  MessageReader reader;
  CHECK(ask(reader, "{V}") == Request::kVersion);
  CHECK(ask(reader, "{I}") == Request::kInfo);
  CHECK(ask(reader, "{P}") == Request::kPhoto);
  CHECK(ask(reader, "{N}") == Request::kNetwork);
  CHECK(ask(reader, "{B}") == Request::kUpdates);
  CHECK(ask(reader, "{F}") == Request::kInstall);
  CHECK(ask(reader, "{R}") == Request::kRobot);
  CHECK(ask(reader, "{R,1}") == Request::kUnknown);
  CHECK(ask(reader, "{W,6869,7061737377}") == Request::kWifi);
  CHECK(ask(reader, "{K,00,04}") == Request::kKeys);
}

void ignoresBytesOutsideBraces() {
  MessageReader reader;
  CHECK(ask(reader, "VIP}\r\n") == Request::kUnknown);
  CHECK(ask(reader, "noise{V}") == Request::kVersion);
}

void refusesWhatItDoesNotKnow() {
  MessageReader reader;
  CHECK(ask(reader, "{}") == Request::kUnknown);
  CHECK(ask(reader, "{X}") == Request::kUnknown);
  CHECK(ask(reader, "{VV}") == Request::kUnknown);
  CHECK(ask(reader, "{V,1}") == Request::kUnknown);
  CHECK(ask(reader, "{W}") == Request::kUnknown);
  const std::string tooLong = "{V," + std::string(300U, '0') + "}";
  CHECK(ask(reader, tooLong.c_str()) == Request::kUnknown);
  CHECK(reader.body()[0] == '\0');
  CHECK(ask(reader, "{V}") == Request::kVersion);  // and it recovers
}

void aNewBraceStartsAgain() {
  MessageReader reader;
  CHECK(ask(reader, "{V2345678901234{P}") == Request::kPhoto);
}

void readsTheWifiSettings() {  // S11
  oc::WifiSettings wifi;
  CHECK(oc::parseWifi("W,612c207b7d,7061737377c3b67264", &wifi));  // any characters, braces and commas too
  CHECK(strcmp(wifi.ssid, "a, {}") == 0 && strcmp(wifi.password, "passw\xc3\xb6rd") == 0);
  CHECK(oc::parseWifi("W,,", &wifi) && wifi.ssid[0] == '\0');  // Wi-Fi off
  const std::string longest = "W," + std::string(64U, '6') + "," + std::string(128U, '7');
  CHECK(oc::parseWifi(longest.c_str(), &wifi) && strlen(wifi.ssid) == 32U && strlen(wifi.password) == 64U);
  const char* const wrong[] = {"W,6869,", "W,6869,37363534333231", ",3736353433323130", "W,6869", "W,",
                               "W,,3736353433323130", "W,686,3736353433323130", "W,68ZZ,3736353433323130",
                               "W,680069,3736353433323130", "W,6869,3736353433323130,00"};
  for (const char* body : wrong) {
    CHECK(!oc::parseWifi(body, &wifi));
  }
  CHECK(!oc::parseWifi(("W," + std::string(66U, '6') + ",3736353433323130").c_str(), &wifi));
  CHECK(!oc::parseWifi(("W,6869," + std::string(130U, '7')).c_str(), &wifi));
}

void readsTheKeys() {  // S12
  oc::Keys keys;
  const std::string link(64U, 'a');
  const std::string updates = "04" + std::string(128U, 'b');
  CHECK(oc::parseKeys(("K," + link + "," + updates).c_str(), &keys));
  CHECK(keys.link[31] == 0xAAU && keys.updates[0] == 0x04U && keys.updates[64] == 0xBBU);
  CHECK(!oc::parseKeys(("K," + link.substr(2) + "," + updates).c_str(), &keys));
  CHECK(!oc::parseKeys(("K," + link + "," + updates + "00").c_str(), &keys));
  CHECK(!oc::parseKeys(("K," + link + ",02" + updates.substr(2)).c_str(), &keys));
  // The longest message fits the reader.
  MessageReader reader;
  CHECK(ask(reader, ("{K," + link + "," + updates + "}").c_str()) == Request::kKeys);
  CHECK(oc::parseKeys(reader.body(), &keys));
}

void writesTheAnswers() {
  char text[128];
  const oc::BoardInfo info = {61000U, 1, 8388608U, 8388608U, 0x3660U, 0, 200000U};
  CHECK(oc::formatInfo(info, text, sizeof text));
  CHECK(strcmp(text, "{I,61000,1,8388608,8388608,13920,0,200000}\n") == 0);
  CHECK(oc::formatPhotoHeader(40000U, 0x00ABCDEFU, text, sizeof text));
  CHECK(strcmp(text, "{P,40000,00abcdef}\n") == 0);
}

void reportsWhatDoesNotFit() {
  char text[8];
  CHECK(!oc::formatPhotoHeader(40000U, 1U, text, sizeof text));
}

}  // namespace

void runUnitTests() {
  readsEachRequest();
  ignoresBytesOutsideBraces();
  refusesWhatItDoesNotKnow();
  aNewBraceStartsAgain();
  readsTheWifiSettings();
  readsTheKeys();
  writesTheAnswers();
  reportsWhatDoesNotFit();
}
