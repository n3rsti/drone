#pragma once

#include <stdint.h>

namespace usbDebug {

void begin();
void scanI2c();
void publish(uint32_t nowMs);

} // namespace usbDebug
