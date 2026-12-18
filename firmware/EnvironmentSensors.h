#pragma once

#include <stdint.h>

namespace environment {

struct BarometerSample {
  uint32_t pressurePa;
  int32_t temperatureCentiC;
};

struct MagnetometerSample {
  int16_t x, y, z;
};

struct MagneticField {
  float x, y, z;
};

struct MagnetometerDiagnostics {
  MagnetometerSample raw;
  uint32_t statusReads;
  uint32_t rawReads;
  uint32_t errors;
  uint32_t halError;
  const char *lastError;
  const char *errorStep;
  uint8_t address;
  uint8_t chipId;
  uint8_t status;
  bool valid;
};

bool readBarometer(BarometerSample &sample);
bool readMagneticField(MagneticField &field, uint32_t nowMs);
MagnetometerDiagnostics magnetometerDiagnostics(uint32_t nowMs);

} // namespace environment
