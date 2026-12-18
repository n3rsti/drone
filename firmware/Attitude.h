#pragma once

#include <math.h>

#include "CrsfThrottle.h"
#include "EnvironmentSensors.h"
#include "Mpu6050.h"

namespace attitude {

constexpr float radiansToDegrees = 57.2957795f;
constexpr uint8_t crsfFrameSize = 10;

struct Angles {
  float roll, pitch, yaw; // Radians; yaw is signed in [-pi, pi].
  bool tiltValid;
  bool headingValid;
};

inline Angles estimate(const imu::Sample &sample, const environment::MagneticField *magnetic) {
  Angles angles = {};
  const float ax = sample.ax;
  const float ay = sample.ay;
  const float az = sample.az;
  if (ax == 0.0f && ay == 0.0f && az == 0.0f) return angles;

  // Gravity-based tilt is meaningful when the vehicle is nearly stationary.
  angles.roll = atan2f(ay, az);
  angles.pitch = atan2f(-ax, sqrtf(ay * ay + az * az));
  angles.tiltValid = true;
  if (magnetic) {
    // Level the magnetic vector. This assumes the two sensors' axes are aligned.
    const float sinRoll = sinf(angles.roll);
    const float cosRoll = cosf(angles.roll);
    const float x = cosf(angles.pitch) * magnetic->x +
                    sinf(angles.pitch) * (sinRoll * magnetic->y + cosRoll * magnetic->z);
    const float y = cosRoll * magnetic->y - sinRoll * magnetic->z;
    if (x != 0.0f || y != 0.0f) {
      angles.yaw = atan2f(-y, x);
      angles.headingValid = true;
    }
  }
  return angles;
}

inline float headingDegrees(const Angles &angles) {
  if (!angles.headingValid) return 0.0f;
  float heading = angles.yaw * radiansToDegrees;
  if (heading < 0.0f) heading += 360.0f;
  return heading >= 359.995f ? 0.0f : heading; // Keep rounded JSON heading below 360.00.
}

inline void writeCrsfAngle(uint8_t *bytes, float radians) {
  const auto bits = static_cast<uint16_t>(static_cast<int16_t>(roundf(radians * 10000.0f)));
  bytes[0] = bits >> 8;
  bytes[1] = bits & 0xffu;
}

inline void encodeCrsf(uint8_t (&frame)[crsfFrameSize], const Angles &angles) {
  frame[0] = crsf::sync;
  frame[1] = 8; // Type, three signed angles, and CRC.
  frame[2] = 0x1e; // CRSF Attitude.
  writeCrsfAngle(frame + 3, angles.pitch);
  writeCrsfAngle(frame + 5, angles.roll);
  writeCrsfAngle(frame + 7, angles.headingValid ? angles.yaw : 0.0f);
  frame[9] = crsf::crc(frame + 2, 7);
}

} // namespace attitude
