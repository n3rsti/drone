#pragma once

#include <stdint.h>

namespace imu {

struct Sample {
  int16_t ax, ay, az;
  int16_t gx, gy, gz;
};

void begin();
void poll(uint32_t nowMs);
bool readLatest(Sample &sample);
uint32_t sampleTimeUs();

} // namespace imu
