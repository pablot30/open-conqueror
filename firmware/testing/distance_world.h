// A simulated tank with an ultrasonic sensor among walls and boxes, for the
// tests of the modes that drive by distance (F7, F8). Every number that isn't
// marked measured is a guess, to be replaced by robot logs.
#ifndef OC_TESTING_DISTANCE_WORLD_H
#define OC_TESTING_DISTANCE_WORLD_H

#include <cmath>
#include <cstdint>
#include <vector>

#include "safety.h"
#include "selfdrive.h"

namespace world {

const double kDeg = 3.14159265358979 / 180.0;

struct Wall {  // a straight piece, in centimetres
  double ax, ay, bx, by;
  bool soft;   // no echo at all, such as cloth
};

template <typename Mode>
struct World {
  std::vector<Wall> walls;
  Mode mode;
  oc::SafetySupervisor safety;  // the real one, so the two are tested together
  // The robot, starting at the origin and facing +x.
  double x = 0.0;
  double y = 0.0;
  double headingRad = 0.0;
  double leftCms = 0.0;
  double rightCms = 0.0;
  double threshold = 25.0;     // percent below which the tracks don't move it
  double cmsPerPercent = 1.0;  // 40% gives about 15 cm/s, as measured on our floor
  double turnWidthCm = 30.0;
  double sensorAheadCm = 8.0;
  double beamDeg = 15.0;       // half the beam, the usual figure for this type
  double mirrorDeg = 35.0;     // a wall slanted more than this gives no echo
  bool held = false;           // the tracks slip: it doesn't move
  bool resend = true;          // the computer keeps the run alive
  bool deaf = false;           // no ping is answered
  bool noFloor = false;
  oc::SignalStatus gyro = oc::SignalStatus::kValid;
  int falseEvery = 0;          // one ping in this many reads 12 cm

  uint32_t nowMs = 5000U;
  int pings = 0;
  int missed = 0;
  oc::ModeResult result = oc::ModeResult::kNone;
  oc::MotorOutput motors = {false, 0, 0};
  double nearestCm = 1000.0;   // the sensor from any wall, ever
  double mostTurned = 0.0;     // degrees, left
  double leastTurned = 0.0;

  void box(double cx, double cy, double half, bool soft = false) {
    walls.push_back({cx - half, cy - half, cx - half, cy + half, soft});
    walls.push_back({cx + half, cy - half, cx + half, cy + half, soft});
    walls.push_back({cx - half, cy - half, cx + half, cy - half, soft});
    walls.push_back({cx - half, cy + half, cx + half, cy + half, soft});
  }
  double sensorX() const { return x + (sensorAheadCm * std::cos(headingRad)); }
  double sensorY() const { return y + (sensorAheadCm * std::sin(headingRad)); }
  double degrees() const { return headingRad / kDeg; }

  // Along one ray: the distance to the nearest wall, or 400, and whether that
  // wall sends the sound back.
  double ray(double angle, bool& echoes) const {
    double best = 400.0;
    echoes = false;
    const double dx = std::cos(angle);
    const double dy = std::sin(angle);
    for (const Wall& wall : walls) {
      const double ex = wall.bx - wall.ax;
      const double ey = wall.by - wall.ay;
      const double cross = (dx * ey) - (dy * ex);
      if (std::fabs(cross) < 1e-9) {
        continue;
      }
      const double qx = wall.ax - sensorX();
      const double qy = wall.ay - sensorY();
      const double along = ((qx * ey) - (qy * ex)) / cross;
      const double part = ((qx * dy) - (qy * dx)) / cross;
      if ((along > 0.0) && (along < best) && (part >= 0.0) && (part <= 1.0)) {
        best = along;
        const double square = std::fabs(cross) / std::hypot(ex, ey);  // 1 when it hits squarely
        echoes = !wall.soft && (square >= std::cos(mirrorDeg * kDeg));
      }
    }
    return best;
  }
  // What a ping hears: the nearest wall in the beam that sends it back.
  double ping() const {
    double best = 400.0;
    for (double off = -beamDeg; off <= beamDeg; off += 3.0) {
      bool echoes = false;
      const double cm = ray(headingRad + (off * kDeg), echoes);
      best = echoes ? std::fmin(best, cm) : best;
    }
    return best;
  }
  double trackSpeed(int16_t pwm) const {
    const double percent = pwm / 2.0;
    const double size = std::fabs(percent);
    const double cms = (size > threshold) ? (size - threshold) * cmsPerPercent : 0.0;
    return (percent < 0.0) ? -cms : cms;
  }

  oc::ModeStep frame() {
    nowMs += 10U;
    oc::ModeInput input;
    input.nowMs = nowMs;
    input.driving = (safety.state() == oc::DriveState::kDriving);
    input.noFloor = noFloor;
    double turned = std::fmod(degrees(), 360.0);
    turned += (turned < 0.0) ? 360.0 : 0.0;
    input.headingCdeg = static_cast<uint16_t>(static_cast<int>(turned * 100.0) % 36000);
    input.rateCdps = static_cast<int32_t>(rate() / kDeg * 100.0);
    input.gyro = gyro;
    input.echo = false;
    input.distanceMm = 0U;
    if ((nowMs % 60U) == 0U) {
      ++pings;
      missed = deaf ? (missed + 1) : 0;
      input.echo = !deaf;
      const bool wrong = (falseEvery > 0) && ((pings % falseEvery) == 0);
      input.distanceMm = static_cast<uint16_t>((wrong ? 12.0 : ping()) * 10.0);
    }
    input.ranging = (missed == 0) ? oc::SignalStatus::kValid
                                  : ((missed < 5) ? oc::SignalStatus::kSubstitute : oc::SignalStatus::kError);
    if (resend && ((nowMs % 100U) == 0U)) {
      mode.request(9U, 40U, nowMs);
    }
    const oc::ModeStep step = mode.update(input);
    if (step.drive) {
      safety.drive(step.left, step.right, step.commandMs);
    }
    if (step.stop) {
      safety.stop();
    }
    if (step.result != oc::ModeResult::kNone) {
      result = step.result;
    }
    safety.setNoFloor(noFloor);
    motors = safety.update(nowMs, 200U, true);
    move();
    return step;
  }
  double rate() const { return held ? 0.0 : (rightCms - leftCms) / turnWidthCm; }
  void move() {
    leftCms += (trackSpeed(motors.left) - leftCms) * 0.12;
    rightCms += (trackSpeed(motors.right) - rightCms) * 0.12;
    const double speed = held ? 0.0 : (leftCms + rightCms) / 2.0;
    headingRad += rate() * 0.01;
    x += speed * std::cos(headingRad) * 0.01;
    y += speed * std::sin(headingRad) * 0.01;
    mostTurned = std::fmax(mostTurned, degrees());
    leastTurned = std::fmin(leastTurned, degrees());
    for (const Wall& wall : walls) {
      const double ex = wall.bx - wall.ax;
      const double ey = wall.by - wall.ay;
      double t = (((sensorX() - wall.ax) * ex) + ((sensorY() - wall.ay) * ey)) / ((ex * ex) + (ey * ey));
      t = std::fmax(0.0, std::fmin(1.0, t));
      nearestCm = std::fmin(nearestCm, std::hypot(sensorX() - wall.ax - (t * ex), sensorY() - wall.ay - (t * ey)));
    }
  }

  void start() {
    safety.drive(0, 0, nowMs);  // the computer's neutral
    mode.request(9U, 40U, nowMs);
  }
  void run(double seconds) {
    for (int i = 0; (i < static_cast<int>(seconds * 100.0)) && (result == oc::ModeResult::kNone); ++i) {
      frame();
    }
  }
  bool runTo(uint8_t phase, double seconds = 30.0) {
    for (int i = 0; (i < static_cast<int>(seconds * 100.0)) && (result == oc::ModeResult::kNone); ++i) {
      frame();
      if (mode.phase() == phase) {
        return true;
      }
    }
    return false;
  }
  bool stopped() const { return (motors.left == 0) && (motors.right == 0); }
};

}  // namespace world

#endif  // OC_TESTING_DISTANCE_WORLD_H
