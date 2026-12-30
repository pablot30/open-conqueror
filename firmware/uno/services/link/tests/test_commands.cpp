// The commands the firmware takes, as the computer sees them (D4). The list is
// a file, so that `dev.py protocol` can compare it between versions.
#include "commands.h"

#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>

#include "check.h"
#include "link.h"

namespace {

std::string outcome(const oc::Command& command) {
  std::ostringstream text;
  switch (command.type) {
    case oc::CommandType::kDrive:
      text << "drive " << int{command.left} << ' ' << int{command.right};
      break;
    case oc::CommandType::kStop:
      text << "stop";
      break;
    case oc::CommandType::kVersion:
      text << "version";
      break;
    case oc::CommandType::kCamera:
      text << "camera " << int{command.pan} << ' ' << int{command.tilt};
      if (command.hasSpeed) {
        text << " speed " << command.speed;
      }
      break;
    case oc::CommandType::kMove:
      text << "move " << int{command.move.id} << " kind " << static_cast<int>(command.move.kind) << " value "
           << command.move.value << " speed " << command.move.speed;
      break;
    case oc::CommandType::kLine:
      text << "line " << int{command.lineId} << " speed " << int{command.lineSpeed};
      break;
    case oc::CommandType::kCalibration:
      text << "calibration";
      break;
    case oc::CommandType::kBootloader:
      text << "bootloader";
      break;
    case oc::CommandType::kInvalid:
      text << "invalid";
      break;
    default:
      text << "a command this test doesn't know: add it to outcome()";
      break;
  }
  return text.str();
}

}  // namespace

void runCommandExamples() {
  std::ifstream file(OC_UNIT_TESTS_DIR "/commands.txt");
  CHECK(file.is_open());
  int examples = 0;
  std::string line;
  while (std::getline(file, line)) {
    if (!line.empty() && (line.back() == '\r')) {
      line.pop_back();  // a Windows checkout
    }
    if (line.empty() || (line[0] == '#')) {
      continue;
    }
    const std::string arrow = " -> ";
    const std::size_t split = line.find(arrow);
    CHECK(split != std::string::npos);
    if (split == std::string::npos) {
      continue;
    }
    ++examples;
    oc::Parser parser;
    oc::Command command = parser.feed('{');
    for (const char c : line.substr(0, split) + "}") {
      command = parser.feed(c);
    }
    const std::string expected = line.substr(split + arrow.size());
    const std::string actual = outcome(command);
    if (actual != expected) {
      std::printf("commands.txt: {%s} is now \"%s\", not \"%s\"\n", line.substr(0, split).c_str(), actual.c_str(),
                  expected.c_str());
    }
    CHECK(actual == expected);
  }
  CHECK(examples > 0);
}
