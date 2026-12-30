#include "server.h"

#include <atomic>
#include <memory>
#include <new>
#include <stdio.h>
#include <string.h>

#include "crypto.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lwip/sockets.h"
#include "pairing.h"
#include "settings.h"
#include "slots.h"
#include "updater.h"

namespace oc {
namespace server {

namespace {
const int64_t kPairingUs = 5000000;  // to prove who it is
const int kSilenceS = 30;            // then a silent computer is dropped
const size_t kPiece = 4096U;         // one flash sector

std::atomic<bool> reachedUs{false};
Answer answerRead = nullptr;

void setTimeouts(int client, int seconds) {
  timeval time = {};
  time.tv_sec = seconds;
  setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &time, sizeof time);
  setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, &time, sizeof time);
}

bool sendText(int client, const char* text) {
  size_t left = strlen(text);
  while (left > 0U) {
    const ssize_t n = send(client, text, left, 0);
    if (n <= 0) {
      return false;
    }
    text += n;
    left -= static_cast<size_t>(n);
  }
  return true;
}

bool receive(int client, uint8_t* data, size_t length) {
  while (length > 0U) {
    const ssize_t n = recv(client, data, length, 0);
    if (n <= 0) {
      return false;
    }
    data += n;
    length -= static_cast<size_t>(n);
  }
  return true;
}

// Waits for one message. Without a deadline, only silence ends it.
bool receiveMessage(int client, MessageReader& reader, int64_t deadlineUs) {
  uint8_t byte = 0;
  while (recv(client, &byte, 1, 0) == 1) {
    if (reader.push(byte)) {
      return true;
    }
    if (deadlineUs != 0 && esp_timer_get_time() > deadlineUs) {
      return false;
    }
  }
  return false;
}

bool sendResult(int client, UpdateResult result) {
  char text[16];
  snprintf(text, sizeof text, "{F,%d}\n", static_cast<int>(result));
  return sendText(client, text);
}

// False: the connection is over. Restarts the board if the update is installed.
bool install(int client, const Keys& keys) {
  uint8_t start[kPackageStart];
  std::unique_ptr<uint8_t[]> piece(new (std::nothrow) uint8_t[kPiece]);
  SlotWriter slot(keys);
  Updater updater(slot);
  if (!piece || !receive(client, start, sizeof start)) {
    return false;
  }
  UpdateResult result = updater.begin(start);
  // The computer waits for this before it sends the firmware.
  if (!sendResult(client, result) || result != UpdateResult::kOk) {
    return false;
  }
  while (updater.remaining() > 0U) {
    const size_t length = updater.remaining() < kPiece ? updater.remaining() : kPiece;
    if (!receive(client, piece.get(), length)) {
      return false;  // the updater abandons what arrived
    }
    result = updater.add(piece.get(), length);
    if (result != UpdateResult::kOk) {
      sendResult(client, result);
      return false;
    }
  }
  result = updater.finish();
  sendResult(client, result);
  if (result == UpdateResult::kOk) {
    shutdown(client, SHUT_WR);
    vTaskDelay(pdMS_TO_TICKS(500));  // the answer goes out first
    esp_restart();
  }
  return false;
}

void serve(int client) {
  Keys keys;
  MessageReader reader;
  if (!settings::loadKeys(&keys)) {
    sendText(client, "{E,3}\n");  // not paired: that needs USB
    return;
  }
  setTimeouts(client, 5);
  uint8_t random[kRandomSize];
  crypto::random(random, sizeof random);
  Pairing pairing(crypto::hmacSha256, keys.link, sizeof keys.link, random);
  char line[Pairing::kLineSize];
  pairing.ask(line);
  if (!sendText(client, line) || !receiveMessage(client, reader, esp_timer_get_time() + kPairingUs) ||
      !pairing.check(reader.body(), line)) {
    vTaskDelay(pdMS_TO_TICKS(500));  // slows down guessing
    sendText(client, "{E,3}\n");
    return;
  }
  if (!sendText(client, line)) {
    return;
  }
  reachedUs = true;
  setTimeouts(client, kSilenceS);
  while (receiveMessage(client, reader, 0)) {
    char text[128];
    const Request request = requestIn(reader.body());
    if (request == Request::kInstall) {
      if (!install(client, keys)) {
        return;
      }
    } else if (!sendText(client, answerRead(request, text, sizeof text) ? text : "{E,1}\n")) {
      return;
    }
  }
}

void run(void*) {
  sockaddr_in here = {};
  here.sin_family = AF_INET;
  here.sin_port = htons(kPort);
  here.sin_addr.s_addr = htonl(INADDR_ANY);
  const int yes = 1;
  const int listener = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
  if (listener < 0 || setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes) != 0 ||
      bind(listener, reinterpret_cast<sockaddr*>(&here), sizeof here) != 0 || listen(listener, 1) != 0) {
    close(listener);
    vTaskDelete(nullptr);
    return;
  }
  for (;;) {
    const int client = accept(listener, nullptr, nullptr);
    if (client < 0) {
      vTaskDelay(pdMS_TO_TICKS(100));
      continue;
    }
    setsockopt(client, IPPROTO_TCP, TCP_NODELAY, &yes, sizeof yes);
    serve(client);
    close(client);
  }
}
}  // namespace

bool begin(Answer answer) {
  answerRead = answer;
  return xTaskCreate(run, "server", 10240, nullptr, 5, nullptr) == pdPASS;
}

bool reached() { return reachedUs; }

}  // namespace server
}  // namespace oc
