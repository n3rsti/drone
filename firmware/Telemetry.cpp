#include "Telemetry.h"

#include <Arduino.h>
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "CrsfThrottle.h"
#include "Mpu6050.h"

namespace {

constexpr uint32_t xiaoBaud = 115200;
constexpr uint32_t xiaoIntervalMs = 50;
constexpr uint32_t radioIntervalMs = 100;
uint32_t lastXiaoMs;
uint32_t lastRadioMs;

struct UartTx {
  DMA_Stream_TypeDef *stream;
  volatile uint32_t *clearFlags;
  uint32_t flags;
  uint8_t buffer[96];

  void begin(USART_TypeDef *uart) {
    stream->PAR = reinterpret_cast<uint32_t>(&uart->DR);
    stream->M0AR = reinterpret_cast<uint32_t>(buffer);
    stream->FCR = 0; // Direct mode, byte transfers, no interrupts.
    uart->CR3 |= USART_CR3_DMAT;
  }

  void send(const void *data, size_t length) {
    // Drop a report rather than waiting on DMA or overwriting its buffer.
    if ((stream->CR & DMA_SxCR_EN) || length == 0 || length > sizeof(buffer)) return;
    memcpy(buffer, data, length);
    *clearFlags = flags;
    stream->NDTR = length;
    __DMB();
    stream->CR = DMA_SxCR_CHSEL_2 | DMA_SxCR_MINC | DMA_SxCR_DIR_0 | DMA_SxCR_EN;
  }
};

// Both TX streams use channel 4. USART1 RX remains on DMA2 Stream 2.
UartTx radio{DMA2_Stream7, &DMA2->HIFCR,
             DMA_HIFCR_CFEIF7 | DMA_HIFCR_CDMEIF7 | DMA_HIFCR_CTEIF7 |
             DMA_HIFCR_CHTIF7 | DMA_HIFCR_CTCIF7, {}};
UartTx xiao{DMA1_Stream6, &DMA1->HIFCR,
            DMA_HIFCR_CFEIF6 | DMA_HIFCR_CDMEIF6 | DMA_HIFCR_CTEIF6 |
            DMA_HIFCR_CHTIF6 | DMA_HIFCR_CTCIF6, {}};

void sendXiao(uint32_t nowMs, const imu::Sample &sample, bool valid,
              uint16_t throttle, bool ready) {
  char line[96];
  const int length = snprintf(line, sizeof(line), "T1,%lu,%u,%d,%d,%d,%d,%d,%d,%u,%u\n",
                              static_cast<unsigned long>(nowMs), unsigned(valid),
                              int(sample.ax), int(sample.ay), int(sample.az),
                              int(sample.gx), int(sample.gy), int(sample.gz),
                              unsigned(throttle), unsigned(ready));
  if (length > 0 && size_t(length) < sizeof(line)) xiao.send(line, length);
}

void writeBigEndian(uint8_t *bytes, int16_t value) {
  const uint16_t bits = static_cast<uint16_t>(value);
  bytes[0] = bits >> 8;
  bytes[1] = bits & 0xffu;
}

void sendAttitude(const imu::Sample &sample) {
  const float ax = sample.ax;
  const float ay = sample.ay;
  const float az = sample.az;
  if (ax == 0 && ay == 0 && az == 0) return; // No usable gravity vector.

  // Gravity-based tilt, only meaningful when nearly stationary. No yaw reference.
  const auto pitch = static_cast<int16_t>(10000.0f * atan2f(-ax, sqrtf(ay * ay + az * az)));
  const auto roll = static_cast<int16_t>(10000.0f * atan2f(ay, az));
  uint8_t frame[10] = {crsf::sync, 8, 0x1e}; // Length, then CRSF Attitude type.
  writeBigEndian(frame + 3, pitch);
  writeBigEndian(frame + 5, roll);
  writeBigEndian(frame + 7, 0); // Required yaw field; zero is a placeholder.
  frame[9] = crsf::crc(frame + 2, 7);
  radio.send(frame, sizeof(frame));
}

} // namespace

void telemetry::begin() {
  __HAL_RCC_USART2_CLK_ENABLE();
  __HAL_RCC_DMA1_CLK_ENABLE();

  GPIO_InitTypeDef pins = {};
  pins.Pin = GPIO_PIN_2; // PA2 = USART2 TX to XIAO D7.
  pins.Mode = GPIO_MODE_AF_PP;
  pins.Speed = GPIO_SPEED_FREQ_HIGH;
  pins.Alternate = GPIO_AF7_USART2;
  HAL_GPIO_Init(GPIOA, &pins);

  USART2->BRR = (HAL_RCC_GetPCLK1Freq() + xiaoBaud / 2u) / xiaoBaud;
  USART2->CR1 = USART_CR1_UE | USART_CR1_TE; // TX-only 8N1.
  xiao.begin(USART2);
  radio.begin(USART1); // Receiver setup already initialized USART1 and DMA2.
}

void telemetry::publish(uint32_t nowMs, uint16_t throttle, bool ready) {
  const bool xiaoDue = uint32_t(nowMs - lastXiaoMs) >= xiaoIntervalMs;
  const bool radioDue = uint32_t(nowMs - lastRadioMs) >= radioIntervalMs;
  if (!xiaoDue && !radioDue) return;

  imu::Sample sample = {};
  const bool valid = imu::readLatest(sample);
  if (xiaoDue) {
    lastXiaoMs = nowMs;
    sendXiao(nowMs, sample, valid, throttle, ready);
  }
  if (radioDue) {
    lastRadioMs = nowMs;
    if (valid) sendAttitude(sample);
  }
}
