#pragma once

#include "EnvironmentSensors.h"

namespace bmp280 {

inline uint16_t littleEndian(const uint8_t *bytes) {
  return uint16_t(bytes[0]) | (uint16_t(bytes[1]) << 8);
}

inline bool compensate(const uint8_t *trim, int32_t adcP, int32_t adcT,
                       environment::BarometerSample &sample) {
  const uint16_t t1 = littleEndian(trim);
  const uint16_t p1 = littleEndian(trim + 6);
  if (!t1 || !p1 || t1 == 0xffff || p1 == 0xffff ||
      adcP == 0x80000 || adcT == 0x80000) return false;

  const auto coefficient = [trim](int index) {
    return static_cast<int16_t>(littleEndian(trim + 2 * index));
  };
  // Bosch BMP280 datasheet: temperature compensation feeds pressure compensation.
  const double delta = adcT / 131072.0 - t1 / 8192.0;
  const double fine = (adcT / 16384.0 - t1 / 1024.0) * coefficient(1) +
                      delta * delta * coefficient(2);
  double a = fine / 2.0 - 64000.0;
  double b = a * a * coefficient(8) / 32768.0 + a * coefficient(7) * 2.0;
  b = b / 4.0 + coefficient(6) * 65536.0;
  a = (coefficient(5) * a * a / 524288.0 + coefficient(4) * a) / 524288.0;
  a = (1.0 + a / 32768.0) * p1;
  if (a == 0.0) return false;
  double pressure = ((1048576.0 - adcP - b / 4096.0) * 6250.0) / a;
  pressure += (coefficient(11) * pressure * pressure / 2147483648.0 +
               pressure * coefficient(10) / 32768.0 + coefficient(9)) / 16.0;
  if (!(pressure > 0.0 && pressure < 200000.0)) return false;

  const double temperature = fine / 51.2;
  sample = {static_cast<uint32_t>(pressure + 0.5),
            static_cast<int32_t>(temperature + (temperature < 0.0 ? -0.5 : 0.5))};
  return true;
}

} // namespace bmp280
