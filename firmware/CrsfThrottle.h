#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace crsf {

struct Channels {
  uint16_t roll, pitch, throttle, yaw, arm;
};

constexpr uint8_t sync = 0xc8; // Serial sync / flight controller address.

inline uint8_t crc(const uint8_t *bytes, size_t count) {
  uint8_t result = 0;
  while (count-- > 0) {
    result ^= *bytes++;
    for (uint8_t bit = 0; bit < 8; ++bit) {
      const uint8_t polynomial = (result & 0x80u) ? 0xd5u : 0u;
      result = (result << 1) ^ polynomial;
    }
  }
  return result;
}

} // namespace crsf

class CrsfThrottleReader {
 public:
  void reset() { used = 0; }

  bool push(uint8_t byte, crsf::Channels &channels) {
    frame[used++] = byte;
    while (used > 0) {
      if (frame[0] != crsf::sync) {
        discard(1);
        continue;
      }
      if (used < 2) return false;
      const size_t length = frame[1]; // Type + payload + CRC.
      if (length < 2 || length > sizeof(frame) - 2) {
        discard(1);
        continue;
      }
      const size_t total = length + 2;
      if (used < total) return false;
      if (crsf::crc(frame + 2, length - 1) != frame[total - 1]) {
        discard(1); // A later byte in this candidate may start a valid frame.
        continue;
      }
      const bool isRc = frame[2] == 0x16 && length == 24;
      if (isRc) {
        const auto channel = [this](unsigned index) {
          const unsigned bit = index * 11;
          const uint8_t *p = frame + 3 + bit / 8;
          const uint32_t packed = p[0] | (p[1] << 8) | (p[2] << 16);
          return uint16_t((packed >> (bit % 8)) & 0x7ffu);
        };
        channels = {channel(0), channel(1), channel(2), channel(3), channel(4)};
      }
      discard(total);
      if (isRc) return true;
    }
    return false;
  }

 private:
  void discard(size_t count) {
    used -= count;
    if (used > 0) memmove(frame, frame + count, used);
  }

  uint8_t frame[64];
  size_t used = 0;
};
