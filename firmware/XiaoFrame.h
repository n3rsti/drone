#pragma once

#include <math.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

namespace xiaoFrame {

constexpr size_t bufferSize = 240;

struct Decimal {
  const char *sign;
  unsigned whole;
  unsigned fraction;
};

inline Decimal decimal(float value) {
  // Keep the conversion bounded and avoid depending on printf float support.
  if (!isfinite(value) || fabsf(value) > 1000000.0f) return {"", 0, 0};
  const auto centi = static_cast<unsigned>(roundf(fabsf(value) * 100.0f));
  return {value < 0.0f && centi != 0 ? "-" : "", centi / 100u, centi % 100u};
}

inline int format(char *line, size_t size, uint32_t timestampMs, float roll, float pitch,
                  float yaw, float altitude, bool armed, bool failsafe) {
  const Decimal r = decimal(roll);
  const Decimal p = decimal(pitch);
  const Decimal y = decimal(yaw);
  const Decimal a = decimal(altitude);
  return snprintf(line, size,
                  "{\"timestampMs\":%lu,\"roll\":%s%u.%02u,\"pitch\":%s%u.%02u,"
                  "\"yaw\":%s%u.%02u,\"altitude\":%s%u.%02u,\"batteryVoltage\":0.00,"
                  "\"isArmed\":%s,\"failsafe\":%s}\n",
                  static_cast<unsigned long>(timestampMs), r.sign, r.whole, r.fraction,
                  p.sign, p.whole, p.fraction, y.sign, y.whole, y.fraction,
                  a.sign, a.whole, a.fraction, armed ? "true" : "false",
                  failsafe ? "true" : "false");
}

} // namespace xiaoFrame
