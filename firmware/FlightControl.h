#pragma once

#include <math.h>
#include <initializer_list>
#include "CrsfThrottle.h"
#include "Mpu6050.h"

namespace flight {

inline float limit(float value, float bound) {
  return fmaxf(-bound, fminf(value, bound));
}

inline float stick(uint16_t raw) {
  const int offset = int(raw) - 992;
  if (offset >= -30 && offset <= 30) return 0;
  return limit((offset + (offset > 0 ? -30 : 30)) / 789.0f, 1);
}

struct RatePid {
  float integral = 0, previous = 0, derivative = 0;
  bool initialized = false;

  // Rates in degrees/s, output in DShot counts. Differentiate measurement
  // rather than error so that a stick step does not kick the motors.
  float step(float target, float rate, float dt, bool yaw, bool saturated) {
    const float error = target - rate;
    if (initialized) {
      derivative += dt / (0.008f + dt) * ((rate - previous) / dt - derivative);
    }
    previous = rate;
    initialized = true;
    if (!saturated || integral * error < 0) {
      integral = limit(integral + error * dt * (yaw ? 0.6f : 1.0f), 55);
    }
    return (yaw ? 1.0f : 1.6f) * error + integral - (yaw ? 0 : 0.012f) * derivative;
  }
};

class Controller {
 public:
  bool ready() const { return armed; }
  bool imuReady() const { return calibrated; }
  float rollDegrees() const { return roll; }
  float pitchDegrees() const { return pitch; }
  const crsf::Channels &channels() const { return rc; }
  bool failsafe() const { return !linked || !calibrated; }
  uint16_t output(unsigned motor) const { return motors[motor]; }

  void reset() {
    linked = false;
    rc = {};
    disarm();
  }

  bool checkTimeout(uint32_t nowMs) {
    if (!linked || uint32_t(nowMs - lastRcMs) < 100) return false;
    reset();
    return true;
  }

  void update(const crsf::Channels &input, uint32_t nowMs) {
    checkTimeout(nowMs);
    for (uint16_t value : {input.roll, input.pitch, input.throttle, input.yaw, input.arm}) {
      if (value < 150 || value > 1850) return reset();
    }
    rc = input;
    linked = true;
    lastRcMs = nowMs;
    if (rc.arm < 1500 && armed) disarm();
    if (armed) {
      if (rc.throttle <= low) stop();
      return;
    }
    if (!calibrated || rc.throttle > low || fabsf(roll) > 8 || fabsf(pitch) > 8 ||
        stick(rc.roll) || stick(rc.pitch) || stick(rc.yaw)) return disarm();
    if (rc.arm <= 500) {
      if (!holding) lowSince = nowMs;
      holding = true;
      qualified = uint32_t(nowMs - lowSince) >= 500;
    } else {
      armed = qualified && rc.arm >= 1500;
      holding = qualified = false;
    }
  }

  // Called on every pass; integrate each timestamp exactly once.
  void poll(const imu::Sample &s, bool valid, uint32_t stamp, uint32_t nowUs) {
    if (!valid || uint32_t(nowUs - stamp) >= 12000 ||
        (!s.ax && !s.ay && !s.az) || fabsf(s.gx) >= 32760 ||
        fabsf(s.gy) >= 32760 || fabsf(s.gz) >= 32760) {
      invalidate();
      return;
    }
    const uint32_t elapsed = stamp - lastSample;
    if (elapsed == 0) return;
    lastSample = stamp;
    if (elapsed >= 12000) invalidate();
    const float dt = elapsed * 1e-6f;
    const float x = s.gx / 131.0f, y = s.gy / 131.0f, z = s.gz / 131.0f;
    const float ax = s.ax / 16384.0f, ay = s.ay / 16384.0f, az = s.az / 16384.0f;
    const float g2 = ax*ax + ay*ay + az*az;
    const float accelRoll = atan2f(ay, az) * 57.29578f;
    const float accelPitch = atan2f(-ax, sqrtf(ay*ay + az*az)) * 57.29578f;
    if (!calibrated) {
      if (fabsf(g2 - 1) > 0.12f || fabsf(accelRoll) > 8 || fabsf(accelPitch) > 8 ||
          fabsf(x) > 5 || fabsf(y) > 5 || fabsf(z) > 5 ||
          (count && (fabsf(x - bx) > 1 || fabsf(y - by) > 1 || fabsf(z - bz) > 1))) {
        count = 0;
        return;
      }
      ++count;
      bx += (x - bx) / count;
      by += (y - by) / count;
      bz += (z - bz) / count;
      roll = accelRoll;
      pitch = accelPitch;
      calibrated = count >= 500;
      return;
    }

    // Small-angle complementary filter with yaw coupling. Body axes:
    // +X forward, +Y left, +Z up. Positive pitch lowers the nose.
    const float p = x - bx, q = y - by, r = z - bz;
    const float yawStep = r * dt * 0.017453293f;
    const float oldRoll = roll;
    roll += p * dt + pitch * yawStep;
    pitch += q * dt - oldRoll * yawStep;
    if (fabsf(g2 - 1) < 0.25f) {
      const float weight = dt / (0.5f + dt);
      roll += weight * (accelRoll - roll);
      pitch += weight * (accelPitch - pitch);
    }
    if (fabsf(roll) > 40 || fabsf(pitch) > 40) return invalidate();
    if (!armed || rc.throttle <= low) return;

    const float a = rollPid.step(4 * (10 * stick(rc.roll) - roll), p, dt, false, saturated);
    const float b = pitchPid.step(4 * (10 * stick(rc.pitch) - pitch), q, dt, false, saturated);
    const float c = yawPid.step(-60 * stick(rc.yaw), r, dt, true, saturated);
    // Quad X, viewed from above: rear right CW, front right CCW,
    // rear left CCW, front left CW. Positive yaw torque turns left.
    const float correction[] = {-a+b+c, -a-b-c, a+b-c, a-b+c};
    const float base = idle + (ceiling - 150 - idle) * fminf(1, (rc.throttle - low) / 1606.0f);
    const float room = fminf(200, fminf(base - idle, ceiling - base));
    float peak = 0;
    for (float v : correction) peak = fmaxf(peak, fabsf(v));
    saturated = peak > room;
    const float scale = saturated ? room / peak : 1;
    for (unsigned i = 0; i < 4; ++i) motors[i] = uint16_t(base + scale * correction[i] + 0.5f);
  }

 private:
  static constexpr uint16_t low = 205, idle = 125, ceiling = 1050;
  uint16_t motors[4] = {};
  crsf::Channels rc = {};
  RatePid rollPid, pitchPid, yawPid;
  uint32_t lastRcMs = 0, lastSample = 0, lowSince = 0;
  unsigned count = 0;
  float bx = 0, by = 0, bz = 0, roll = 0, pitch = 0;
  bool calibrated = false, linked = false, holding = false, qualified = false;
  bool armed = false, saturated = false;

  void stop() {
    for (auto &motor : motors) motor = 0;
    rollPid = pitchPid = yawPid = {};
    saturated = false;
  }
  void disarm() {
    armed = holding = qualified = false;
    stop();
  }
  void invalidate() {
    calibrated = false;
    count = 0;
    disarm();
  }
};

} // namespace flight
