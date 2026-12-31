#include <cstring>

#include "check.h"
#include "commands.h"
#include "link.h"

using oc::Command;
using oc::CommandType;

namespace {

// Feeds a string and returns the last complete command, or kNone.
Command feedAll(oc::Parser& parser, const char* text) {
  Command last = oc::parseMessage("");
  last.type = CommandType::kNone;
  for (const char* c = text; *c != '\0'; ++c) {
    const Command command = parser.feed(*c);
    if (command.type != CommandType::kNone) {
      last = command;
    }
  }
  return last;
}

void parsesDrive() {
  const Command command = oc::parseMessage("D,50,-100");
  CHECK(command.type == CommandType::kDrive);
  CHECK(command.left == 50);
  CHECK(command.right == -100);
}

void rejectsBadDrive() {
  CHECK(oc::parseMessage("D,101,0").type == CommandType::kInvalid);
  CHECK(oc::parseMessage("D,0,-101").type == CommandType::kInvalid);
  CHECK(oc::parseMessage("D,1000,0").type == CommandType::kInvalid);
  CHECK(oc::parseMessage("D,5").type == CommandType::kInvalid);
  CHECK(oc::parseMessage("D,5,").type == CommandType::kInvalid);
  CHECK(oc::parseMessage("D,5,5,5").type == CommandType::kInvalid);
  CHECK(oc::parseMessage("D,-,5").type == CommandType::kInvalid);
  CHECK(oc::parseMessage("D50,50").type == CommandType::kInvalid);
  CHECK(oc::parseMessage("").type == CommandType::kInvalid);
}

void parsesStopAndVersion() {
  CHECK(oc::parseMessage("S").type == CommandType::kStop);
  CHECK(oc::parseMessage("V").type == CommandType::kVersion);
  const Command camera = oc::parseMessage("P,60,120");
  CHECK(camera.type == CommandType::kCamera && camera.pan == 60U && camera.tilt == 120U);
  CHECK(oc::parseMessage("P,0,180").type == CommandType::kCamera);
  CHECK(oc::parseMessage("P,181,90").type == CommandType::kInvalid);
  CHECK(oc::parseMessage("P,-1,90").type == CommandType::kInvalid);
  CHECK(oc::parseMessage("P,90").type == CommandType::kInvalid);
  CHECK(!camera.hasSpeed);
  const Command slow = oc::parseMessage("P,60,120,25");
  CHECK(slow.type == CommandType::kCamera && slow.hasSpeed && slow.speed == 25U);
  const Command jump = oc::parseMessage("P,60,120,0");
  CHECK(jump.type == CommandType::kCamera && jump.hasSpeed && jump.speed == 0U);
  CHECK(oc::parseMessage("P,60,120,999").type == CommandType::kCamera);
  CHECK(oc::parseMessage("P,60,120,1000").type == CommandType::kInvalid);
  CHECK(oc::parseMessage("P,60,120,-1").type == CommandType::kInvalid);
  CHECK(oc::parseMessage("P,60,120,").type == CommandType::kInvalid);
  CHECK(oc::parseMessage("P,60,120,5,6").type == CommandType::kInvalid);
  CHECK(oc::parseMessage("P,181,90,50").type == CommandType::kInvalid);
  CHECK(oc::parseMessage("SS").type == CommandType::kInvalid);
}

void parsesMoves() {  // F19, protocol 9
  const Command turn = oc::parseMessage("M,7,1,-90,45");
  CHECK(turn.type == CommandType::kMove);
  CHECK(turn.move.id == 7U && turn.move.kind == oc::MoveKind::kTurn);
  CHECK(turn.move.value == -90 && turn.move.speed == 45);
  const Command straight = oc::parseMessage("M,255,2,20,-30");
  CHECK(straight.type == CommandType::kMove);
  CHECK(straight.move.id == 255U && straight.move.kind == oc::MoveKind::kStraight);
  CHECK(straight.move.value == 20 && straight.move.speed == -30);
  // Every limit, on both sides.
  const char* const valid[] = {"M,1,1,720,180", "M,1,1,-720,10", "M,1,1,1,90", "M,1,1,-1,90",
                               "M,1,2,1,100",   "M,1,2,100,-100", "M,1,2,5,1",  "M,1,2,5,-1"};
  for (const char* body : valid) {
    CHECK(oc::parseMessage(body).type == CommandType::kMove);
  }
  const char* const outside[] = {
      "M,0,1,90,90",    "M,256,1,90,90",  "M,-1,1,90,90",  // id 1 to 255
      "M,1,0,90,90",    "M,1,3,90,90",    "M,1,-1,90,90",  // kind 1 or 2
      "M,1,1,0,90",     "M,1,1,721,90",   "M,1,1,-721,90",  // turn: -720 to 720, not 0
      "M,1,1,90,9",     "M,1,1,90,181",   "M,1,1,90,-90",   // turn rate: 10 to 180
      "M,1,2,0,50",     "M,1,2,101,50",   "M,1,2,-5,50",    // straight: 1 to 100 tenths
      "M,1,2,5,0",      "M,1,2,5,101",    "M,1,2,5,-101",   // straight speed: -100 to 100, not 0
  };
  for (const char* body : outside) {
    CHECK(oc::parseMessage(body).type == CommandType::kInvalid);
  }
}

void rejectsMalformedMoves() {  // F19, protocol 9
  const char* const malformed[] = {
      "M",          "M,",           "M,1",          "M,1,1",        "M,1,1,90",      "M,1,1,90,",
      "M,1,1,90,90,", "M,1,1,90,90,1", "M1,1,90,90", "M,1,1,,90",   "M,1,1,9x,90",   "M,1,1,90,90 ",
      "M,1,1,1000,90", "M,1,1,90,1000", "M,1,1,-,90", "M,a,1,90,90", "MM,1,1,90,90", "M,1,1,--9,90",
  };
  for (const char* body : malformed) {
    CHECK(oc::parseMessage(body).type == CommandType::kInvalid);
  }
  // The longest move fits the parser's buffer, and arrives whole through it.
  oc::Parser parser;
  const Command longest = feedAll(parser, "{M,255,1,-720,180}");
  CHECK(longest.type == CommandType::kMove && longest.move.value == -720);
}

void writesTheMoveResult() {  // F19, protocol 9: {R,id,result,turned}
  oc::MessageWriter message('R');
  message.field(static_cast<int32_t>(255));
  message.field(static_cast<int32_t>(oc::MoveResult::kTimedOut));
  message.field(static_cast<int32_t>(-72199));
  CHECK(message.finish());
  CHECK(std::strcmp(message.data(), "{R,255,5,-72199}") == 0);
}

void bridgeDisconnectStops() {
  // The stock camera bridge sends this when a client disconnects.
  CHECK(oc::parseMessage("\"N\":100").type == CommandType::kStop);
  CHECK(oc::parseMessage("\"N\":1").type == CommandType::kInvalid);
}

void parserFindsMessagesInNoise() {
  oc::Parser parser;
  CHECK(feedAll(parser, "junk\r\n{D,10,20}\n").type == CommandType::kDrive);
  CHECK(feedAll(parser, "}}}").type == CommandType::kNone);
}

void newBraceRestarts() {
  oc::Parser parser;
  const Command command = feedAll(parser, "{D,10{S}");
  CHECK(command.type == CommandType::kStop);
}

void overlongMessageIsInvalid() {
  oc::Parser parser;
  CHECK(feedAll(parser, "{SSSSSSSSSSSSSSSSSSSSSSSSSSSSSSSS}").type == CommandType::kInvalid);
  // The parser recovers for the next message.
  CHECK(feedAll(parser, "{S}").type == CommandType::kStop);
}

void writesTelemetry() {
  oc::MessageWriter message('T');
  message.field(static_cast<int32_t>(1234));
  message.field(static_cast<int32_t>(-182));
  message.field(static_cast<int32_t>(0));
  message.field("abc");
  CHECK(message.finish());
  CHECK(std::strcmp(message.data(), "{T,1234,-182,0,abc}") == 0);
  CHECK(message.length() == std::strlen("{T,1234,-182,0,abc}"));
}

void writesExtremeNumbers() {
  oc::MessageWriter message('X');
  message.field(static_cast<int32_t>(2147483647));
  message.field(static_cast<int32_t>(-2147483647 - 1));
  CHECK(message.finish());
  CHECK(std::strcmp(message.data(), "{X,2147483647,-2147483648}") == 0);
}

void parsesModes() {  // F7
  const Command mode = oc::parseMessage("A,200,2,40");
  CHECK(mode.type == CommandType::kMode && mode.lineId == 200U && mode.mode == oc::ModeId::kAvoid);
  CHECK(mode.lineSpeed == 40U);
  CHECK(oc::parseMessage("A,1,3,40").mode == oc::ModeId::kFollow);  // F8
  CHECK(oc::parseMessage("A,1,4,40").mode == oc::ModeId::kCheck);   // F20
  CHECK(oc::parseMessage("A,1,5,40").mode == oc::ModeId::kScan);    // F21
  const char* const bad[] = {"A", "A,1", "A,1,2", "A,0,2,40", "A,256,2,40", "A,1,1,40", "A,1,6,40", "A,1,2,60", "A,1,2,40,1"};
  for (const char* body : bad) {
    CHECK(oc::parseMessage(body).type == CommandType::kInvalid);
  }
}

void parsesLineTracking() {  // F6
  const oc::Command line = oc::parseMessage("L,200,35");
  CHECK(line.type == CommandType::kLine && line.lineId == 200U && line.lineSpeed == 35U);
  const char* bad[] = {"L", "L,1", "L,0,35", "L,256,35", "L,1,14", "L,1,61", "L,1,-35", "L,1,35,1", "L,1,35x"};
  for (const char* body : bad) {
    CHECK(oc::parseMessage(body).type == CommandType::kInvalid);
  }
  CHECK(oc::parseMessage("C").type == CommandType::kCalibration);  // T5
  CHECK(oc::parseMessage("C,1").type == CommandType::kInvalid);
}

void refusesOverflow() {
  oc::MessageWriter message('X');
  for (int i = 0; i < 20; ++i) {
    message.field(static_cast<int32_t>(123456));
  }
  CHECK(!message.finish());
  CHECK(message.length() == 0U);
}

}  // namespace

void runUnitTests() {
  parsesDrive();
  rejectsBadDrive();
  parsesStopAndVersion();
  parsesMoves();
  rejectsMalformedMoves();
  writesTheMoveResult();
  bridgeDisconnectStops();
  parserFindsMessagesInNoise();
  newBraceRestarts();
  overlongMessageIsInvalid();
  writesTelemetry();
  writesExtremeNumbers();
  parsesLineTracking();
  parsesModes();
  refusesOverflow();
  runCommandExamples();
}
