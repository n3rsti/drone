#pragma once

#include <stdint.h>

namespace flight { class Controller; }

namespace usbDebug {

void begin();
void scanI2c();
void publish(uint32_t nowMs, const flight::Controller &controller);

} // namespace usbDebug
