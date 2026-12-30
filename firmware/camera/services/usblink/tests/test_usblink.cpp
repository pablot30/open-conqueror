#include <string.h>

#include "check.h"
#include "usblink.h"

using oc::Request;
using oc::RequestReader;

namespace {

// Pushes text and returns the last request it completed.
Request ask(RequestReader& reader, const char* text) {
  Request last = Request::kNone;
  for (const char* p = text; *p != '\0'; ++p) {
    const Request r = reader.push(static_cast<uint8_t>(*p));
    if (r != Request::kNone) {
      last = r;
    }
  }
  return last;
}

void readsEachRequest() {
  RequestReader reader;
  CHECK(ask(reader, "{V}") == Request::kVersion);
  CHECK(ask(reader, "{I}") == Request::kInfo);
  CHECK(ask(reader, "{P}") == Request::kPhoto);
}

void ignoresBytesOutsideBraces() {
  RequestReader reader;
  CHECK(ask(reader, "VIP}\r\n") == Request::kNone);
  CHECK(ask(reader, "noise{V}") == Request::kVersion);
}

void refusesWhatItDoesNotKnow() {
  RequestReader reader;
  CHECK(ask(reader, "{}") == Request::kUnknown);
  CHECK(ask(reader, "{X}") == Request::kUnknown);
  CHECK(ask(reader, "{VV}") == Request::kUnknown);
  CHECK(ask(reader, "{V23456789012345678901234567890}") == Request::kUnknown);
  CHECK(ask(reader, "{V}") == Request::kVersion);  // and it recovers
}

void aNewBraceStartsAgain() {
  RequestReader reader;
  CHECK(ask(reader, "{V2345678901234{P}") == Request::kPhoto);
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
  writesTheAnswers();
  reportsWhatDoesNotFit();
}
