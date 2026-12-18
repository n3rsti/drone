#include "../Bmp280Compensation.h"

#include <assert.h>
#include <stddef.h>

int main() {
  // Worked calibration example from the BMP280 datasheet.
  constexpr int coefficients[] = {
    27504, 26435, -1000, 36477, -10685, 3024, 2855, 140, -7, 15500, -14600, 6000,
  };
  uint8_t trim[24] = {};
  for (size_t i = 0; i < sizeof(coefficients) / sizeof(coefficients[0]); ++i) {
    const uint16_t bits = static_cast<uint16_t>(coefficients[i]);
    trim[i * 2] = bits & 0xffu;
    trim[i * 2 + 1] = bits >> 8;
  }

  environment::BarometerSample sample = {};
  assert(bmp280::compensate(trim, 415148, 519888, sample));
  assert(sample.pressurePa == 100653);
  assert(sample.temperatureCentiC == 2508);
  assert(!bmp280::compensate(trim, 0x80000, 519888, sample));
  assert(!bmp280::compensate(trim, 415148, 0x80000, sample));
  trim[6] = trim[7] = 0;
  assert(!bmp280::compensate(trim, 415148, 519888, sample));
}
