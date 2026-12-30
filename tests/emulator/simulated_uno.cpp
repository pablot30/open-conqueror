// The real UNO firmware on the simulated robot of firmware/uno/tests, running in
// real time. robot_bridge.py joins its standard input and output to the emulated
// camera board's serial line.
//
// On its standard input, a byte 1 presses key 1 on the IR remote (line tracking).
// On its standard error it writes a line whenever the motors change:
// the computer's clock in ms, and each track's PWM.
#include <fcntl.h>
#include <time.h>
#include <unistd.h>

#include <cstdio>
#include <string>

#include "robot.h"

namespace {
double nowMs() {
  timespec t = {};
  clock_gettime(CLOCK_MONOTONIC, &t);
  return static_cast<double>(t.tv_sec) * 1000.0 + static_cast<double>(t.tv_nsec) / 1.0e6;
}
}  // namespace

int main() {
  fcntl(0, F_SETFL, O_NONBLOCK);
  robot.powerOn();
  const double start = nowMs();
  int left = 0;
  int right = 0;
  for (uint32_t ms = 0U;; ++ms) {
    while (nowMs() - start < static_cast<double>(ms)) {
      usleep(200);
    }
    char bytes[256];
    const ssize_t n = read(0, bytes, sizeof bytes);
    if (n == 0) {
      return 0;
    }
    for (ssize_t i = 0; i < n; ++i) {
      if (bytes[i] == 1) {
        robot.pressKey(kKeyOne);
      } else {
        robot.send(std::string(1U, bytes[i]));
      }
    }
    robot.run(1U);
    if (!robot.fromRobot.empty()) {
      if (write(1, robot.fromRobot.data(), robot.fromRobot.size()) < 0) {
        return 1;
      }
      robot.clear();
    }
    if (robot.left() != left || robot.right() != right || ms == 0U) {
      left = robot.left();
      right = robot.right();
      std::fprintf(stderr, "%.1f %d %d\n", nowMs(), left, right);
    }
  }
}
