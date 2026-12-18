#pragma once

#include <stdint.h>

namespace i2cDiagnostics {

constexpr uint8_t firstAddress = 0x08;
constexpr uint8_t lastAddress = 0x77;

struct ScanResult {
  uint8_t addresses[lastAddress - firstAddress + 1];
  uint8_t count;
  uint8_t stoppedAt;
  bool complete;
};

// Call after I2C initialization, before polling the normal sensor driver.
ScanResult scanBeforePolling();

} // namespace i2cDiagnostics
