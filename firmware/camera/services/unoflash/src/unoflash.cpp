#include "unoflash.h"

#include <string.h>

namespace oc {
namespace {

constexpr size_t kPage = 128;
constexpr uint32_t kFirmwareBaud = 9600;
constexpr uint32_t kLoaderBaud = 115200;

// What the UNO's firmware understands (firmware/uno/hal/bootloader).
constexpr char kRequest[] = "{U,328}";
constexpr char kAccepted[] = "{U,1}";
constexpr char kRefusal[] = "{U,0}";
constexpr size_t kReplyLength = sizeof(kAccepted) - 1;
constexpr uint32_t kReplyMs = 300;
constexpr uint32_t kBlinkMs = 700;  // the bootloader blinks first, for about 0.4 s

// The part of STK500 version 1 that the bootloader, Optiboot 4.4, speaks.
constexpr uint8_t kGetSync = 0x30;
constexpr uint8_t kLoadAddress = 0x55;
constexpr uint8_t kWritePage = 0x64;
constexpr uint8_t kReadPage = 0x74;
constexpr uint8_t kReadSignature = 0x75;
constexpr uint8_t kLeave = 0x51;
constexpr uint8_t kEnd = 0x20;
constexpr uint8_t kInSync = 0x14;
constexpr uint8_t kOk = 0x10;
constexpr uint32_t kAnswerMs = 100;
constexpr uint32_t kSyncMs = 600;  // a call during the blinking is answered after it

constexpr int kConnectRounds = 4;
constexpr int kSyncTries = 4;
constexpr int kChipTries = 3;
constexpr int kMaxFailures = 8;

constexpr uint8_t kAtmega328p[] = {0x1E, 0x95, 0x0F};
constexpr uint8_t kLoaderStart[] = {0x11, 0x24, 0x84, 0xB7, 0x14, 0xBE, 0x81, 0xFF, 0xF0, 0xD0};
constexpr uint8_t kLoaderVersion[] = {0x04, 0x04};
constexpr size_t kLoaderVersionAt = 0x7FFE;

// The first page while an update is under way: it sends every start back into the
// bootloader, just past the check that would start the firmware (0x7E0A).
constexpr uint8_t kPlaceholder[] = {
    0xF8, 0x94,              // cli
    0x11, 0x24,              // clr r1
    0x08, 0xE0, 0x0E, 0xBF,  // SPH = 0x08
    0x0F, 0xEF, 0x0D, 0xBF,  // SPL = 0xFF
    0x0C, 0x94, 0x05, 0x3F,  // jmp 0x7E0A
};

enum class Connection : uint8_t { kLoader, kRefused, kNoAnswer };

class Flasher {
 public:
  explicit Flasher(UnoPort& port) : port_(port) {}

  Connection connect() {
    for (int round = 0; round < kConnectRounds; ++round) {
      const Connection reply = askFirmware();
      if (reply == Connection::kRefused) {
        return reply;
      }
      if (reply == Connection::kLoader) {
        port_.sleepMs(kBlinkMs);
      }
      // Without a reply it may already be in the bootloader, after an interruption.
      port_.setBaud(kLoaderBaud);
      if (sync()) {
        return Connection::kLoader;
      }
    }
    return Connection::kNoAnswer;
  }

  // After a failure it's usually still in the bootloader, so that comes first: the
  // firmware's request, at another speed, could make the bootloader restart.
  bool reconnect() {
    port_.setBaud(kLoaderBaud);
    return sync() || connect() == Connection::kLoader;
  }

  bool knownChip() {
    uint8_t signature[sizeof(kAtmega328p)];
    return command(&kReadSignature, 1, signature, sizeof(signature)) &&
           memcmp(signature, kAtmega328p, sizeof(signature)) == 0 &&
           matches(kUnoFlashLimit, kLoaderStart, sizeof(kLoaderStart)) &&
           matches(kLoaderVersionAt, kLoaderVersion, sizeof(kLoaderVersion));
  }

  bool matches(size_t address, const uint8_t* expected, size_t length) {
    const uint8_t request[] = {kReadPage, 0, static_cast<uint8_t>(length), 'F'};
    uint8_t found[kPage];
    return length <= kPage && loadAddress(address) &&
           command(request, sizeof(request), found, length) &&
           memcmp(found, expected, length) == 0;
  }

  bool writePage(size_t address, const uint8_t (&page)[kPage]) {
    if (address + kPage > kUnoFlashLimit || !loadAddress(address)) {
      return false;
    }
    // The last of these is the memory type, normally 'F', which this bootloader
    // ignores. Here it repeats the length: if one of the bytes gets lost, the
    // bootloader reads its neighbour as the length, and must still wait for a whole
    // page. With fewer it would find a wrong end and restart into an erased page.
    uint8_t request[4 + kPage] = {kWritePage, 0, kPage, kPage};
    memcpy(request + 4, page, kPage);
    return command(request, sizeof(request), nullptr, 0) && matches(address, page, kPage);
  }

  void leave() { command(&kLeave, 1, nullptr, 0); }

 private:
  // kLoader means it's on its way there.
  Connection askFirmware() {
    port_.setBaud(kFirmwareBaud);
    clearInput();
    port_.write(reinterpret_cast<const uint8_t*>(kRequest), sizeof(kRequest) - 1);
    // Telemetry may arrive first, so this looks for the reply among other bytes.
    char last[kReplyLength] = {};
    for (uint32_t waited = 0; waited < kReplyMs;) {
      uint8_t byte;
      if (port_.read(&byte, 1, 10) == 0) {
        waited += 10;
        continue;
      }
      ++waited;  // a byte takes about 1 ms, so a talkative line can't hold us here
      memmove(last, last + 1, kReplyLength - 1);
      last[kReplyLength - 1] = static_cast<char>(byte);
      if (memcmp(last, kAccepted, kReplyLength) == 0) {
        return Connection::kLoader;
      }
      if (memcmp(last, kRefusal, kReplyLength) == 0) {
        return Connection::kRefused;
      }
    }
    return Connection::kNoAnswer;
  }

  // One call at a time: while it blinks, the chip can only hold a few bytes.
  bool sync() {
    const uint8_t call[] = {kGetSync, kEnd};
    for (int i = 0; i < kSyncTries; ++i) {
      clearInput();
      port_.write(call, sizeof(call));
      if (answered(nullptr, 0, kSyncMs)) {
        return true;
      }
    }
    return false;
  }

  bool loadAddress(size_t address) {
    const size_t word = address / 2;
    const uint8_t request[] = {kLoadAddress, static_cast<uint8_t>(word), static_cast<uint8_t>(word >> 8)};
    return command(request, sizeof(request), nullptr, 0);
  }

  bool command(const uint8_t* request, size_t length, uint8_t* answer, size_t answerLength) {
    clearInput();
    port_.write(request, length);
    port_.write(&kEnd, 1);
    if (answered(answer, answerLength, kAnswerMs)) {
      return true;
    }
    completeCommand(length);
    return false;
  }

  bool answered(uint8_t* answer, size_t length, uint32_t timeoutMs) {
    uint8_t byte;
    if (port_.read(&byte, 1, timeoutMs) != 1 || byte != kInSync) {
      return false;
    }
    if (length > 0 && port_.read(answer, length, kAnswerMs) != length) {
      return false;
    }
    return port_.read(&byte, 1, kAnswerMs) == 1 && byte == kOk;
  }

  // If the bootloader missed bytes, it's still waiting for them, with the page
  // perhaps already erased. Left alone it would restart after about 1 s, into that
  // page. So this sends what's missing: the page gets wrong contents, but the
  // bootloader stays with us and the page can be written again at once.
  void completeCommand(size_t length) {
    for (size_t i = 0; i <= length; ++i) {
      uint8_t byte;
      port_.write(&kEnd, 1);
      if (port_.read(&byte, 1, 3) == 1) {
        break;
      }
    }
    port_.sleepMs(20);
    clearInput();
  }

  void clearInput() {
    uint8_t scrap[32];
    for (int i = 0; i < 64 && port_.read(scrap, sizeof(scrap), 0) > 0; ++i) {
    }
  }

  UnoPort& port_;
};

bool looksLikeFirmware(const uint8_t* image, size_t length) {
  // Every UNO firmware starts with a jump, its reset vector.
  return image != nullptr && length >= 4 && length <= kUnoFlashLimit && image[0] == 0x0C && image[1] == 0x94;
}

void fillPage(uint8_t (&page)[kPage], const uint8_t* data, size_t length) {
  memset(page, 0xFF, kPage);
  memcpy(page, data, length < kPage ? length : kPage);
}

}  // namespace

FlashResult updateUno(UnoPort& port, const uint8_t* image, size_t length) {
  if (!looksLikeFirmware(image, length)) {
    return FlashResult::kBadImage;
  }
  Flasher flasher(port);
  switch (flasher.connect()) {
    case Connection::kRefused:
      return FlashResult::kRefused;
    case Connection::kNoAnswer:
      return FlashResult::kNoAnswer;
    case Connection::kLoader:
      break;
  }
  // Asked again, because a lost byte looks the same as a wrong chip.
  for (int i = 1; !flasher.knownChip(); ++i) {
    if (i == kChipTries) {
      flasher.leave();
      return FlashResult::kWrongChip;
    }
    if (!flasher.reconnect()) {
      return FlashResult::kNoAnswer;
    }
  }

  // The placeholder first, then every other page, and the real first page last.
  const size_t pages = (length + kPage - 1) / kPage;
  int failures = 0;
  for (size_t step = 0; step <= pages; ++step) {
    const size_t address = step == pages ? 0 : step * kPage;
    uint8_t page[kPage];
    if (step == 0) {
      fillPage(page, kPlaceholder, sizeof(kPlaceholder));
    } else {
      fillPage(page, image + address, length - address);
    }
    // Not rewriting a placeholder that's there avoids erasing the first page again.
    bool done = step == 0 && flasher.matches(0, page, kPage);
    while (!done && !flasher.writePage(address, page)) {
      if (++failures > kMaxFailures) {
        return FlashResult::kIncomplete;
      }
      // It may have been written and only the answer lost. If the bootloader has
      // restarted meanwhile, it has to be called again.
      done = flasher.matches(address, page, kPage);
      if (!done && !flasher.reconnect()) {
        return FlashResult::kIncomplete;
      }
    }
  }
  flasher.leave();
  return FlashResult::kDone;
}

}  // namespace oc
