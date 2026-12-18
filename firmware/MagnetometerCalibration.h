#pragma once

#include "EnvironmentSensors.h"

namespace magnetometerCalibration {

inline environment::MagneticField installedQmc5883p(const environment::MagnetometerSample &raw) {
  // Bench calibration for this airframe. The 0°/180° pair estimates the
  // hard-iron midpoint; the 90° sample estimates the transverse amplitude.
  constexpr float offsetX = -540.0f;
  constexpr float offsetY = 120.0f;
  constexpr float gainY = 160.0f / 140.0f; // Match Y amplitude to X; nearly aligned axes.
  // Level samples cannot establish the offset or gain of Z.
  return {float(raw.x) - offsetX, (float(raw.y) - offsetY) * gainY, float(raw.z)};
}

} // namespace magnetometerCalibration
