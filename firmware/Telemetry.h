#pragma once

#include <stdint.h>

namespace telemetry {

void begin();
void publish(uint32_t nowMs, bool ready, bool failsafe);

} // namespace telemetry
