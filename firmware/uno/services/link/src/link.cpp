#include "link.h"

namespace oc {

namespace {

bool equals(const char* a, const char* b) {
  while ((*a != '\0') && (*a == *b)) {
    ++a;
    ++b;
  }
  return *a == *b;
}

// Reads an optional '-' and one to three digits. Advances text past them.
bool readInt(const char*& text, int16_t& value) {
  bool negative = false;
  if (*text == '-') {
    negative = true;
    ++text;
  }
  int16_t result = 0;
  uint8_t digits = 0U;
  while ((*text >= '0') && (*text <= '9')) {
    if (digits == 3U) {
      return false;
    }
    result = static_cast<int16_t>((result * 10) + (*text - '0'));
    ++digits;
    ++text;
  }
  if (digits == 0U) {
    return false;
  }
  value = negative ? static_cast<int16_t>(-result) : result;
  return true;
}

Command make(CommandType type) {
  Command command;
  command.type = type;
  command.left = 0;
  command.right = 0;
  command.pan = 0U;
  command.tilt = 0U;
  command.hasSpeed = false;
  command.speed = 0U;
  command.move = {0U, MoveKind::kTurn, 0, 0};
  command.lineId = 0U;
  command.lineSpeed = 0U;
  command.mode = ModeId::kAvoid;
  return command;
}

// Reads ",number" up to kMaxFields times, to the end of the text. Returns how
// many there were, or 0 if anything else is in it.
const uint8_t kMaxFields = 4U;
uint8_t readFields(const char* text, int16_t values[kMaxFields]) {
  uint8_t count = 0U;
  while (*text != '\0') {
    if ((count == kMaxFields) || (*text != ',')) {
      return 0U;
    }
    ++text;
    if (!readInt(text, values[count])) {
      return 0U;
    }
    ++count;
  }
  return count;
}

bool inPercentRange(int16_t value) { return (value >= -100) && (value <= 100); }
bool inAngleRange(int16_t value) { return (value >= 0) && (value <= 180); }
bool idValid(int16_t value) { return (value >= 1) && (value <= 255); }

// Each of these fills in command from a message's fields, and returns false,
// in which case command isn't used, if they aren't within their limits.

bool parseDrive(const int16_t* values, uint8_t count, Command& command) {
  if ((count != 2U) || !inPercentRange(values[0]) || !inPercentRange(values[1])) {
    return false;
  }
  command.type = CommandType::kDrive;
  command.left = static_cast<int8_t>(values[0]);
  command.right = static_cast<int8_t>(values[1]);
  return true;
}

bool parseCamera(const int16_t* values, uint8_t count, Command& command) {
  if ((count < 2U) || (count > 3U) || !inAngleRange(values[0]) || !inAngleRange(values[1])) {
    return false;
  }
  if (count == 3U) {  // optional speed, in degrees a second
    if ((values[2] < 0) || (values[2] > kMaxCameraSpeedDps)) {
      return false;
    }
    command.hasSpeed = true;
    command.speed = static_cast<uint16_t>(values[2]);
  }
  command.type = CommandType::kCamera;
  command.pan = static_cast<uint8_t>(values[0]);
  command.tilt = static_cast<uint8_t>(values[1]);
  return true;
}

bool parseMove(const int16_t* values, uint8_t count, Command& command) {
  // The fields are id, kind, value and speed.
  if ((count != 4U) || !idValid(values[0]) || (values[1] < 1) || (values[1] > 2)) {
    return false;
  }
  command.type = CommandType::kMove;
  command.move.id = static_cast<uint8_t>(values[0]);
  command.move.kind = static_cast<MoveKind>(values[1]);
  command.move.value = values[2];
  command.move.speed = values[3];
  return moveRequestValid(command.move);
}

bool parseLine(const int16_t* values, uint8_t count, Command& command) {
  // The fields are id and speed.
  if ((count != 2U) || !idValid(values[0]) || !lineSpeedValid(values[1])) {
    return false;
  }
  command.type = CommandType::kLine;
  command.lineId = static_cast<uint8_t>(values[0]);
  command.lineSpeed = static_cast<uint8_t>(values[1]);
  return true;
}

bool parseMode(const int16_t* values, uint8_t count, Command& command) {
  // The fields are id, mode and speed.
  if ((count != 3U) || !idValid(values[0]) || !modeRequestValid(values[1], values[2])) {
    return false;
  }
  command.type = CommandType::kMode;
  command.lineId = static_cast<uint8_t>(values[0]);
  command.lineSpeed = static_cast<uint8_t>(values[2]);
  command.mode = static_cast<ModeId>(values[1]);
  return true;
}

}  // namespace

Command parseMessage(const char* body) {
  if (equals(body, "C")) {
    return make(CommandType::kCalibration);
  }
  if (equals(body, "S") || equals(body, "\"N\":100")) {
    return make(CommandType::kStop);
  }
  if (equals(body, "V")) {
    return make(CommandType::kVersion);
  }
  Command command = make(CommandType::kInvalid);
  if (*body == '\0') {
    return command;
  }
  int16_t values[kMaxFields] = {0, 0, 0, 0};
  const uint8_t count = readFields(body + 1, values);
  bool valid = false;
  switch (*body) {
    case 'D':
      valid = parseDrive(values, count, command);
      break;
    case 'P':
      valid = parseCamera(values, count, command);
      break;
    case 'M':
      valid = parseMove(values, count, command);
      break;
    case 'L':
      valid = parseLine(values, count, command);
      break;
    case 'A':
      valid = parseMode(values, count, command);
      break;
    default:
      break;
  }
  if (!valid) {
    command.type = CommandType::kInvalid;
  }
  return command;
}

Command Parser::feed(char c) {
  if (c == '{') {
    inMessage_ = true;
    overflow_ = false;
    length_ = 0U;
    return make(CommandType::kNone);
  }
  if (!inMessage_) {
    return make(CommandType::kNone);
  }
  if (c == '}') {
    inMessage_ = false;
    if (overflow_) {
      return make(CommandType::kInvalid);
    }
    body_[length_] = '\0';
    return parseMessage(body_);
  }
  if (length_ < kMaxBodyLength) {
    body_[length_] = c;
    ++length_;
  } else {
    overflow_ = true;
  }
  return make(CommandType::kNone);
}

MessageWriter::MessageWriter(char type) {
  put('{');
  put(type);
}

void MessageWriter::put(char c) {
  // Leave room for the closing brace.
  if (length_ < (kCapacity - 1U)) {
    buffer_[length_] = c;
    ++length_;
  } else {
    overflow_ = true;
  }
}

void MessageWriter::field(int32_t value) {
  put(',');
  // Work with the magnitude as unsigned, so INT32_MIN doesn't overflow.
  uint32_t magnitude = static_cast<uint32_t>(value);
  if (value < 0) {
    put('-');
    magnitude = 0U - magnitude;
  }
  char digits[10];
  uint8_t count = 0U;
  do {
    digits[count] = static_cast<char>('0' + (magnitude % 10U));
    ++count;
    magnitude /= 10U;
  } while (magnitude != 0U);
  while (count > 0U) {
    --count;
    put(digits[count]);
  }
}

void MessageWriter::field(const char* text) {
  put(',');
  while (*text != '\0') {
    put(*text);
    ++text;
  }
}

bool MessageWriter::finish() {
  if (overflow_) {
    return false;
  }
  buffer_[length_] = '}';
  ++length_;
  buffer_[length_] = '\0';
  finished_ = true;
  return true;
}

}  // namespace oc
