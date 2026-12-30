#include <string.h>

#include <deque>
#include <string>
#include <vector>

#include "check.h"
#include "unoflash.h"

using oc::FlashResult;
using oc::updateUno;

namespace {

constexpr size_t kPages = 6;
constexpr size_t kPage = 128;
constexpr size_t kSize = kPages * kPage - 50;

std::vector<uint8_t> firmware(uint8_t seed) {
  std::vector<uint8_t> image(kSize);
  for (size_t i = 0; i < kSize; ++i) {
    image[i] = static_cast<uint8_t>(seed + i * 7 + i / kPage);
  }
  image[0] = 0x0C;
  image[1] = 0x94;
  return image;
}

const std::vector<uint8_t> kOld = firmware(1);
const std::vector<uint8_t> kNew = firmware(90);

// A UNO with the factory bootloader, byte by byte. It models what matters here: the
// erase before the data arrives, the restart after silence or a wrong end, and which
// firmware a start runs. The rehearsal in simavr runs the real bootloader instead.
class FakeUno : public oc::UnoPort {
 public:
  enum class State { kOff, kFirmware, kBlinking, kListening, kLost };

  FakeUno() : flash(0x8000, 0xFF) {
    memcpy(flash.data(), kOld.data(), kSize);
    const uint8_t loader[] = {0x11, 0x24, 0x84, 0xB7, 0x14, 0xBE, 0x81, 0xFF, 0xF0, 0xD0};
    memcpy(&flash[0x7E00], loader, sizeof(loader));
    flash[0x7FFE] = flash[0x7FFF] = 0x04;
    start();
  }

  std::vector<uint8_t> flash;
  State state = State::kOff;
  bool refuse = false;
  bool ranAMix = false;      // the one thing that must never happen
  bool wroteLoader = false;
  int events = 0;            // bytes sent, erases and writes
  int cutAt = -1;            // the power fails at this event
  int dropSentAt = -1;       // this byte never reaches the UNO
  int dropAnswerAt = -1;     // this byte of the answers never arrives
  int answers = 0;

  bool holds(const std::vector<uint8_t>& image) const { return memcmp(flash.data(), image.data(), kSize) == 0; }

  // The known gap: the power failed while the first page itself was being replaced.
  bool firstPageHalfWritten() const {
    return flash[0] != 0xF8 && memcmp(flash.data(), kOld.data(), kPage) != 0 &&
           memcmp(flash.data(), kNew.data(), kPage) != 0;
  }

  void powerUp() {
    cutAt = -1;
    start();
  }

  void setBaud(uint32_t value) override { baud_ = value; }

  void write(const uint8_t* data, size_t length) override {
    for (size_t i = 0; i < length; ++i) {
      advance(baud_ == 9600 ? 1.04 : 0.087);
      const int event = events;
      if (tick() && event != dropSentAt) {
        receive(data[i]);
      }
    }
  }

  size_t read(uint8_t* data, size_t length, uint32_t timeoutMs) override {
    for (uint32_t waited = 0; out_.size() < length && waited < timeoutMs; ++waited) {
      advance(1);
    }
    size_t n = 0;
    for (; n < length && !out_.empty(); ++n) {
      data[n] = out_.front();
      out_.pop_front();
    }
    return n;
  }

  void sleepMs(uint32_t ms) override { advance(ms); }

 private:
  bool tick() {
    if (events++ == cutAt) {
      state = State::kOff;
      out_.clear();
    }
    return state != State::kOff;
  }

  void start() {
    in_.clear();
    text_.clear();
    if (flash[0] == 0xF8 && flash[1] == 0x94) {  // the placeholder
      enterLoader();
    } else if (holds(kOld) || holds(kNew)) {
      state = State::kFirmware;
    } else {
      ranAMix = ranAMix || !firstPageHalfWritten();
      state = State::kLost;
    }
  }

  void enterLoader() {
    state = State::kBlinking;
    until_ = now_ + 400;
    in_.clear();
  }

  void advance(double ms) {
    now_ += ms;
    if (state == State::kBlinking && now_ >= until_) {
      state = State::kListening;
      until_ = now_ + 1000;
      run();
    } else if (state == State::kListening && now_ >= until_) {
      start();
    }
  }

  void answer(const uint8_t* data, size_t length) {
    for (size_t i = 0; i < length; ++i) {
      if (answers++ != dropAnswerAt) {
        out_.push_back(data[i]);
      }
    }
  }

  void receive(uint8_t byte) {
    if (state == State::kFirmware && baud_ == 9600) {
      text_ += static_cast<char>(byte);
      if (text_.find("{U,328}") != std::string::npos) {
        text_.clear();
        const char* reply = refuse ? "{T,1,2}{U,0}" : "{T,1,2}{U,1}";
        answer(reinterpret_cast<const uint8_t*>(reply), strlen(reply));
        if (!refuse) {
          enterLoader();
        }
      }
    } else if (state == State::kBlinking && baud_ == 115200 && in_.size() < 2) {
      in_.push_back(byte);
    } else if (state == State::kListening && baud_ == 115200) {
      until_ = now_ + 1000;
      in_.push_back(byte);
      run();
    }
  }

  void run() {
    if (in_.empty()) {
      return;
    }
    const uint8_t command = in_[0];
    // As in Optiboot 4.4: the first length byte and the memory type are ignored.
    const size_t pageLength = in_.size() > 2 ? in_[2] : kPage;
    const size_t arguments = command == 0x55 ? 2 : command == 0x74 ? 3 : command == 0x64 ? 3 + pageLength : 0;
    if (command == 0x64 && in_.size() == 4) {
      wroteLoader = wroteLoader || address_ >= 0x7E00;
      memset(&flash[address_], 0xFF, kPage);
      if (!tick()) {
        return;
      }
    }
    if (in_.size() < arguments + 2) {
      return;
    }
    const std::vector<uint8_t> all = in_;
    in_.clear();
    if (all.back() != 0x20) {
      start();
      return;
    }
    const uint8_t inSync = 0x14, ok = 0x10;
    if (command == 0x64) {
      memcpy(&flash[address_], &all[4], pageLength / 2);
      if (!tick()) {
        return;
      }
      memcpy(&flash[address_], &all[4], pageLength);
      if (!tick()) {
        return;
      }
    }
    answer(&inSync, 1);
    if (command == 0x55) {
      address_ = static_cast<size_t>(all[1] | all[2] << 8) * 2;
    } else if (command == 0x74) {
      answer(&flash[address_], all[2]);
    } else if (command == 0x75) {
      const uint8_t signature[] = {0x1E, 0x95, 0x0F};
      answer(signature, 3);
    }
    answer(&ok, 1);
    if (command == 0x51) {
      start();
    }
  }

  uint32_t baud_ = 9600;
  double now_ = 0;
  double until_ = 0;
  size_t address_ = 0;
  std::vector<uint8_t> in_;
  std::deque<uint8_t> out_;
  std::string text_;
};

FlashResult update(FakeUno& uno) { return updateUno(uno, kNew.data(), kNew.size()); }

int eventsOfOneUpdate() {
  FakeUno uno;
  update(uno);
  return uno.events;
}

void updates() {
  FakeUno uno;
  CHECK(update(uno) == FlashResult::kDone);
  CHECK(uno.holds(kNew));
  CHECK(uno.state == FakeUno::State::kFirmware);
  CHECK(!uno.ranAMix);
}

// D2: the power fails at every byte sent, every erase and every write in turn.
void survivesAPowerCutAnywhere() {
  const int total = eventsOfOneUpdate();
  CHECK(total > 100);
  int lost = 0;
  for (int cut = 0; cut < total; ++cut) {
    FakeUno uno;
    uno.cutAt = cut;
    update(uno);
    const bool gap = uno.firstPageHalfWritten();
    uno.powerUp();
    const FlashResult again = update(uno);
    CHECK(!uno.ranAMix);
    CHECK(!uno.wroteLoader);
    if (gap) {
      // Nothing can answer, so it has to ask for help.
      ++lost;
      CHECK(again == FlashResult::kNoAnswer);
    } else {
      CHECK(again == FlashResult::kDone);
      CHECK(uno.holds(kNew));
      CHECK(uno.state == FakeUno::State::kFirmware);
    }
  }
  // Two writes of the first page: the placeholder, and the real one.
  CHECK(lost > 0);
  CHECK(lost <= 2 * static_cast<int>(kPage + 3));
}

void survivesALostByteAnywhere() {
  const int total = eventsOfOneUpdate();
  for (int i = 0; i < total; ++i) {
    FakeUno uno;
    uno.dropSentAt = i;
    CHECK(update(uno) == FlashResult::kDone);
    CHECK(uno.holds(kNew));
    CHECK(!uno.ranAMix);
  }
}

void survivesALostAnswerAnywhere() {
  FakeUno counting;
  update(counting);
  for (int i = 0; i < counting.answers; ++i) {
    FakeUno uno;
    uno.dropAnswerAt = i;
    CHECK(update(uno) == FlashResult::kDone);
    CHECK(uno.holds(kNew));
    CHECK(!uno.ranAMix);
  }
}

void leavesARefusingUnoAlone() {
  FakeUno uno;
  uno.refuse = true;
  CHECK(update(uno) == FlashResult::kRefused);
  CHECK(uno.holds(kOld));
}

void refusesAnotherBootloader() {
  FakeUno uno;
  uno.flash[0x7E08] ^= 1;
  CHECK(update(uno) == FlashResult::kWrongChip);
  CHECK(uno.holds(kOld));
  FakeUno other;
  other.flash[0x7FFF] = 8;
  CHECK(update(other) == FlashResult::kWrongChip);
  CHECK(other.holds(kOld));
}

void refusesABadImage() {
  FakeUno uno;
  std::vector<uint8_t> image(oc::kUnoFlashLimit + 1, 0);
  image[0] = 0x0C;
  image[1] = 0x94;
  CHECK(updateUno(uno, image.data(), image.size()) == FlashResult::kBadImage);
  CHECK(updateUno(uno, image.data(), 0) == FlashResult::kBadImage);
  CHECK(updateUno(uno, nullptr, 100) == FlashResult::kBadImage);
  image[0] = 0xFF;
  CHECK(updateUno(uno, image.data(), 1000) == FlashResult::kBadImage);
  CHECK(uno.events == 0);
}

void theLongestImageStopsBeforeTheBootloader() {
  FakeUno uno;
  std::vector<uint8_t> image(oc::kUnoFlashLimit, 0x5A);
  image[0] = 0x0C;
  image[1] = 0x94;
  CHECK(updateUno(uno, image.data(), image.size()) == FlashResult::kDone);
  CHECK(!uno.wroteLoader);
  CHECK(memcmp(uno.flash.data(), image.data(), image.size()) == 0);
}

void givesUpOnASilentUno() {
  FakeUno uno;
  uno.state = FakeUno::State::kOff;
  CHECK(update(uno) == FlashResult::kNoAnswer);
}

}  // namespace

void runUnitTests() {
  updates();
  survivesAPowerCutAnywhere();
  survivesALostByteAnywhere();
  survivesALostAnswerAnywhere();
  leavesARefusingUnoAlone();
  refusesAnotherBootloader();
  refusesABadImage();
  theLongestImageStopsBeforeTheBootloader();
  givesUpOnASilentUno();
}
