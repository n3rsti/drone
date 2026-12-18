#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

namespace crsf {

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

  bool push(uint8_t byte, uint16_t &channel) {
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
        // CH3 starts at bit 22 of the payload of packed 11-bit channels.
        channel = ((frame[5] >> 6) | (frame[6] << 2) | (frame[7] << 10)) & 0x7ffu;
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

class BenchThrottle {
 public:
  static constexpr uint16_t maxThrottle = 100; // Previous test's DShot command, not RPM.
  static constexpr uint16_t lowChannel = 205; // Measured Jumper Smart minimum: 191.

  void reset() {
    haveChannel = holdingLow = enabled = false;
    command = 0;
  }

  bool checkTimeout(uint32_t nowMs) {
    if (!haveChannel || uint32_t(nowMs - lastChannelMs) < timeoutMs) return false;
    reset();
    return true;
  }

  void update(uint16_t channel, uint32_t nowMs) {
    checkTimeout(nowMs);
    lastChannelMs = nowMs;
    haveChannel = true;
    if (channel <= lowChannel) {
      command = 0;
      if (!holdingLow) {
        holdingLow = true;
        lowSinceMs = nowMs;
      }
      if (uint32_t(nowMs - lowSinceMs) >= lowHoldMs) enabled = true;
      return;
    }

    holdingLow = false;
    if (!enabled) return;
    if (channel >= highChannel) {
      command = maxThrottle;
      return;
    }
    // DShot values 1–47 are special commands, not throttle.
    command = minThrottle + uint32_t(channel - lowChannel) * (maxThrottle - minThrottle) /
                                (highChannel - lowChannel);
  }

  uint16_t output() const { return command; }
  bool ready() const { return enabled; }
  bool failsafe() const { return !haveChannel; }

 private:
  static constexpr uint16_t highChannel = 1811;
  static constexpr uint16_t minThrottle = 48;
  static constexpr uint32_t timeoutMs = 100;
  static constexpr uint32_t lowHoldMs = 500;
  static_assert(maxThrottle >= minThrottle && maxThrottle <= 100, "Bench throttle out of range");

  uint32_t lastChannelMs = 0;
  uint32_t lowSinceMs = 0;
  uint16_t command = 0;
  bool haveChannel = false;
  bool holdingLow = false;
  bool enabled = false;
};
