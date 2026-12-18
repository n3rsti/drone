#include "../Attitude.h"
#include "../MagnetometerCalibration.h"

#include <assert.h>

int main() {
  const imu::Sample level = {0, 0, 16384, 0, 0, 0};
  uint8_t frame[attitude::crsfFrameSize] = {};

  const environment::MagneticField eastField = {0, -100, 25};
  const auto east = attitude::estimate(level, &eastField);
  assert(east.tiltValid && east.headingValid);
  assert(fabsf(attitude::headingDegrees(east) - 90.0f) < 0.01f);
  attitude::encodeCrsf(frame, east);
  assert(frame[0] == crsf::sync && frame[1] == 8 && frame[2] == 0x1e);
  assert(frame[3] == 0 && frame[4] == 0 && frame[5] == 0 && frame[6] == 0);
  assert(frame[7] == 0x3d && frame[8] == 0x5c); // +15708.
  assert(frame[9] == crsf::crc(frame + 2, 7));

  const environment::MagneticField westField = {0, 100, 25};
  const auto west = attitude::estimate(level, &westField);
  assert(fabsf(attitude::headingDegrees(west) - 270.0f) < 0.01f);
  attitude::encodeCrsf(frame, west);
  assert(frame[7] == 0xc2 && frame[8] == 0xa4); // -15708, not +47124.

  const auto noMag = attitude::estimate(level, nullptr);
  assert(noMag.tiltValid && !noMag.headingValid);
  attitude::encodeCrsf(frame, noMag);
  assert(frame[7] == 0 && frame[8] == 0);

  const auto noImu = attitude::estimate({}, &eastField);
  assert(!noImu.tiltValid && !noImu.headingValid);

  const auto field0 = magnetometerCalibration::installedQmc5883p({-380, 130, 25});
  const auto field90 = magnetometerCalibration::installedQmc5883p({-550, 260, 25});
  const auto field180 = magnetometerCalibration::installedQmc5883p({-700, 110, 25});
  assert(field0.x == 160.0f && fabsf(field90.y - 160.0f) < 0.01f);
  assert(field0.z == 25.0f);
  assert(fabsf(attitude::headingDegrees(attitude::estimate(level, &field0)) - 355.9f) < 0.1f);
  assert(fabsf(attitude::headingDegrees(attitude::estimate(level, &field90)) - 266.4f) < 0.1f);
  assert(fabsf(attitude::headingDegrees(attitude::estimate(level, &field180)) - 175.9f) < 0.1f);
}
