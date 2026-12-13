#pragma once

#include <stdint.h>

namespace telemetry {

void begin();
void publish(uint32_t nowMs, uint16_t throttle, bool ready);

} // namespace telemetry
