#include "Telemetry.h"

#include <Arduino.h>
#include <math.h>
#include <string.h>

#include "Attitude.h"
#include "EnvironmentSensors.h"
#include "Mpu6050.h"
#include "XiaoFrame.h"

namespace {

constexpr uint32_t xiaoBaud = 115200;
constexpr uint32_t xiaoIntervalMs = 50;
constexpr uint32_t radioIntervalMs = 100;
uint32_t lastXiaoMs;
uint32_t lastRadioMs;
uint32_t referencePressurePa;

template <size_t bufferSize>
struct UartTx {
  DMA_Stream_TypeDef *stream;
  volatile uint32_t *clearFlags;
  uint32_t flags;
  uint8_t buffer[bufferSize];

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
UartTx<attitude::crsfFrameSize> radio{DMA2_Stream7, &DMA2->HIFCR,
             DMA_HIFCR_CFEIF7 | DMA_HIFCR_CDMEIF7 | DMA_HIFCR_CTEIF7 |
             DMA_HIFCR_CHTIF7 | DMA_HIFCR_CTCIF7, {}};
UartTx<xiaoFrame::bufferSize> xiao{DMA1_Stream6, &DMA1->HIFCR,
            DMA_HIFCR_CFEIF6 | DMA_HIFCR_CDMEIF6 | DMA_HIFCR_CTEIF6 |
            DMA_HIFCR_CHTIF6 | DMA_HIFCR_CTCIF6, {}};

void sendXiao(uint32_t nowMs, const attitude::Angles &angles, bool ready, bool failsafe) {
  float altitude = 0.0f;
  environment::BarometerSample barometer = {};
  if (environment::readBarometer(barometer) && barometer.pressurePa != 0) {
    if (referencePressurePa == 0) referencePressurePa = barometer.pressurePa;
    const float ratio = float(barometer.pressurePa) / float(referencePressurePa);
    altitude = 44330.0f * (1.0f - powf(ratio, 0.19029495f));
  }

  char line[xiaoFrame::bufferSize];
  const int length = xiaoFrame::format(line, sizeof(line), nowMs,
                                       angles.roll * attitude::radiansToDegrees,
                                       angles.pitch * attitude::radiansToDegrees,
                                       attitude::headingDegrees(angles), altitude, ready, failsafe);
  if (length > 0 && size_t(length) < sizeof(line)) xiao.send(line, length);
}

void sendAttitude(const attitude::Angles &angles) {
  uint8_t frame[attitude::crsfFrameSize];
  attitude::encodeCrsf(frame, angles);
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

void telemetry::publish(uint32_t nowMs, bool ready, bool failsafe) {
  const bool xiaoDue = uint32_t(nowMs - lastXiaoMs) >= xiaoIntervalMs;
  const bool radioDue = uint32_t(nowMs - lastRadioMs) >= radioIntervalMs;
  if (!xiaoDue && !radioDue) return;

  imu::Sample sample = {};
  attitude::Angles angles = {};
  if (imu::readLatest(sample)) {
    environment::MagneticField magnetic = {};
    const bool magneticValid = environment::readMagneticField(magnetic, nowMs);
    angles = attitude::estimate(sample, magneticValid ? &magnetic : nullptr);
  }
  if (xiaoDue) {
    lastXiaoMs = nowMs;
    sendXiao(nowMs, angles, ready, failsafe);
  }
  if (radioDue) {
    lastRadioMs = nowMs;
    if (angles.tiltValid) sendAttitude(angles);
  }
}
