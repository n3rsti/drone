#include <Arduino.h>
#include "CrsfThrottle.h"
#include "Mpu6050.h"
#include "FlightControl.h"
#include "Telemetry.h"
#include "UsbDebug.h"

#if !defined(ARDUINO_ARCH_STM32) || !defined(STM32F411xE)
#error "Select STM32 MCU based boards > Generic STM32F4 series > BlackPill F411CE."
#endif

// Verify motor order and IMU axes with propellers removed before flight.
constexpr uint16_t signalA = GPIO_PIN_6 | GPIO_PIN_7; // S1, S2: PA6, PA7
constexpr uint16_t signalB = GPIO_PIN_0 | GPIO_PIN_1; // S3, S4: PB0, PB1
constexpr uint32_t frameIntervalUs = 2000;
constexpr uint32_t armingFrames = 5000000u / frameIntervalUs;
constexpr uint32_t bitsPerFrame = 16;
constexpr uint32_t crsfBaud = 420000;
constexpr uint32_t rxBufferSize = 256;
constexpr uint32_t rxPollLimitUs = 5000; // Less than one full DMA buffer at 420 kbaud (6.1 ms).
alignas(4) volatile uint8_t rxBuffer[rxBufferSize];
uint32_t rxReadIndex = 0;
uint32_t lastRxPollUs;
uint32_t lastFrameUs;
uint32_t zeroHighTicks;
uint32_t oneHighTicks;
uint32_t timeoutCycles;
CrsfThrottleReader receiver;
flight::Controller controller;

constexpr uint16_t makePacket(uint16_t throttle) {
  const uint16_t payload = throttle << 1u; // No telemetry request.
  const uint16_t checksum = (payload ^ (payload >> 4u) ^ (payload >> 8u)) & 0x0fu;
  return (payload << 4u) | checksum;
}

static_assert(makePacket(0) == 0x0000 && makePacket(100) == 0x0c84,
              "Unexpected DShot packet encoding");

static void configureSignals(uint32_t mode) {
  HAL_GPIO_WritePin(GPIOA, signalA, GPIO_PIN_RESET);
  HAL_GPIO_WritePin(GPIOB, signalB, GPIO_PIN_RESET);
  GPIO_InitTypeDef pins = {};
  pins.Mode = mode;
  pins.Pull = GPIO_NOPULL;
  pins.Speed = GPIO_SPEED_FREQ_HIGH;
  pins.Alternate = GPIO_AF2_TIM3;
  pins.Pin = signalA;
  HAL_GPIO_Init(GPIOA, &pins);
  pins.Pin = signalB;
  HAL_GPIO_Init(GPIOB, &pins);
}

static uint32_t timerClockHz() {
  RCC_ClkInitTypeDef clocks = {};
  uint32_t flashLatency;
  HAL_RCC_GetClockConfig(&clocks, &flashLatency);
  const uint32_t pclk = HAL_RCC_GetPCLK1Freq();
  if ((RCC->DCKCFGR & RCC_DCKCFGR_TIMPRE) != 0u) {
    return (clocks.APB1CLKDivider == RCC_HCLK_DIV1 ||
            clocks.APB1CLKDivider == RCC_HCLK_DIV2 ||
            clocks.APB1CLKDivider == RCC_HCLK_DIV4)
               ? HAL_RCC_GetHCLKFreq()
               : 4u * pclk;
  }
  return clocks.APB1CLKDivider == RCC_HCLK_DIV1 ? pclk : 2u * pclk;
}

static void setCompare(uint32_t ticks) {
  TIM3->CCR1 = ticks;
  TIM3->CCR2 = ticks;
  TIM3->CCR3 = ticks;
  TIM3->CCR4 = ticks;
}

static void stopOutputs() {
  // Disconnect timer from the pins first, even if a frame timed out.
  configureSignals(GPIO_MODE_OUTPUT_PP);
  TIM3->CR1 = TIM_CR1_URS | TIM_CR1_ARPE;
  TIM3->CCER = 0;
}

static bool waitForOverflow(uint32_t started) {
  while ((TIM3->SR & TIM_SR_UIF) == 0u) {
    if (uint32_t(DWT->CYCCNT - started) >= timeoutCycles) {
      return false;
    }
  }
  TIM3->SR = 0;
  return true;
}

static bool sendFrame(bool stop) {
  // Prepare independent pulses before masking interrupts. The first period
  // is LOW; each overflow loads the next four preloaded compare values.
  uint32_t pulses[bitsPerFrame][4];
  for (unsigned motor = 0; motor < 4; ++motor) {
    const uint16_t packet = makePacket(stop ? 0 : controller.output(motor));
    for (unsigned bit = 0; bit < bitsPerFrame; ++bit) {
      pulses[bit][motor] = (packet & (0x8000u >> bit)) ? oneHighTicks : zeroHighTicks;
    }
  }
  const auto queueBit = [&](unsigned bit) {
    TIM3->CCR1 = pulses[bit][0];
    TIM3->CCR2 = pulses[bit][1];
    TIM3->CCR3 = pulses[bit][2];
    TIM3->CCR4 = pulses[bit][3];
  };
  const uint32_t irqState = __get_PRIMASK();
  __disable_irq();
  const uint32_t started = DWT->CYCCNT;
  queueBit(0);
  TIM3->CR1 = TIM_CR1_URS | TIM_CR1_ARPE | TIM_CR1_CEN;

  bool ok = true;
  for (uint32_t bit = 0; bit < bitsPerFrame; ++bit) {
    if (!waitForOverflow(started)) {
      ok = false;
      break;
    }
    if (bit + 1u < bitsPerFrame) queueBit(bit + 1u);
  }
  if (ok) {
    // The 16th pulse is active now. Queue LOW for the next period.
    setCompare(0);
    ok = waitForOverflow(started);
  }

  if (ok) {
    TIM3->CR1 = TIM_CR1_URS | TIM_CR1_ARPE;
    TIM3->CNT = 0;
    TIM3->SR = 0;
  } else {
    stopOutputs();
  }
  __set_PRIMASK(irqState);
  return ok;
}

static void timerFault() {
  // Permanent fast blinking on failure. Signal pins stay LOW.
  for (;;) {
    digitalWrite(PC13, LOW);
    delay(100);
    digitalWrite(PC13, HIGH);
    delay(100);
  }
}

static void armEsc() {
  for (uint32_t frame = 0; frame < armingFrames; ++frame) {
    const uint32_t started = micros();
    if ((frame % 250u) == 0u) {
      digitalWrite(PC13, (frame / 250u) % 2u == 0u ? LOW : HIGH);
    }
    if (!sendFrame(true)) timerFault();
    while (uint32_t(micros() - started) < frameIntervalUs) {}
  }
}

static void configureReceiver() {
  __HAL_RCC_USART1_CLK_ENABLE();
  __HAL_RCC_DMA2_CLK_ENABLE();

  GPIO_InitTypeDef pins = {};
  pins.Mode = GPIO_MODE_AF_PP;
  pins.Pull = GPIO_PULLUP;
  pins.Speed = GPIO_SPEED_FREQ_HIGH;
  pins.Alternate = GPIO_AF7_USART1;
  pins.Pin = GPIO_PIN_15; // PA15 = TX.
  HAL_GPIO_Init(GPIOA, &pins);
  pins.Pin = GPIO_PIN_3; // PB3 = RX.
  HAL_GPIO_Init(GPIOB, &pins);

  // USART1_RX uses DMA2 Stream 2, Channel 4 on the F411. DMA keeps receiving
  // while sendFrame masks interrupts for longer than a UART byte.
  DMA2_Stream2->PAR = reinterpret_cast<uint32_t>(&USART1->DR);
  DMA2_Stream2->M0AR = reinterpret_cast<uint32_t>(rxBuffer);
  DMA2_Stream2->NDTR = rxBufferSize;
  DMA2_Stream2->FCR = 0; // Direct mode, byte transfers, no interrupts.
  DMA2_Stream2->CR = DMA_SxCR_CHSEL_2 | DMA_SxCR_PL_1 | DMA_SxCR_MINC |
                     DMA_SxCR_CIRC | DMA_SxCR_EN;

  // Non-inverted full-duplex 8N1, oversampling by 16.
  USART1->BRR = (HAL_RCC_GetPCLK2Freq() + crsfBaud / 2u) / crsfBaud;
  USART1->CR3 = USART_CR3_DMAR;
  USART1->CR1 = USART_CR1_UE | USART_CR1_TE | USART_CR1_RE;
  lastRxPollUs = micros();
}

static void pollReceiver() {
  const uint32_t nowUs = micros();
  const uint32_t elapsedUs = nowUs - lastRxPollUs;
  lastRxPollUs = nowUs;
  const uint32_t nowMs = millis();
  if (controller.checkTimeout(nowMs)) receiver.reset();

  constexpr uint32_t errorMask = USART_SR_ORE | USART_SR_FE | USART_SR_NE;
  const bool uartError = (USART1->SR & errorMask) != 0u;
  if (uartError) (void)USART1->DR; // Read SR followed by DR to clear errors.
  const uint32_t writeIndex = (rxBufferSize - DMA2_Stream2->NDTR) % rxBufferSize;
  __DMB();
  if (uartError || elapsedUs >= rxPollLimitUs || (DMA2_Stream2->CR & DMA_SxCR_EN) == 0u) {
    rxReadIndex = writeIndex;
    receiver.reset();
    controller.reset();
    return;
  }

  while (rxReadIndex != writeIndex) {
    const uint8_t byte = rxBuffer[rxReadIndex];
    rxReadIndex = (rxReadIndex + 1u) % rxBufferSize;
    crsf::Channels channel;
    if (receiver.push(byte, channel)) {
      controller.update(channel, nowMs);
    }
  }
}

static void configureEsc() {
  __HAL_RCC_GPIOA_CLK_ENABLE();
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_TIM3_CLK_ENABLE();
  configureSignals(GPIO_MODE_OUTPUT_PP);
  pinMode(PC13, OUTPUT);
  digitalWrite(PC13, HIGH); // BlackPill LED is active low.

  // Round to timer ticks: 3.333 us period, 1.250/2.500 us high for zero/one.
  const uint32_t timerHz = timerClockHz();
  const uint32_t bitTicks = (timerHz + 150000u) / 300000u;
  zeroHighTicks = (timerHz + 400000u) / 800000u;
  oneHighTicks = (timerHz + 200000u) / 400000u;
  timeoutCycles = (HAL_RCC_GetHCLKFreq() / 1000000u) * 150u;
  CoreDebug->DEMCR |= CoreDebug_DEMCR_TRCENA_Msk;
  DWT->CYCCNT = 0;
  DWT->CTRL |= DWT_CTRL_CYCCNTENA_Msk;

  TIM3->CR1 = TIM_CR1_URS | TIM_CR1_ARPE;
  TIM3->DIER = 0;
  TIM3->PSC = 0;
  TIM3->ARR = bitTicks - 1u;
  // PWM mode 1 (OCxM = 110), with preload on each compare register.
  TIM3->CCMR1 = TIM_CCMR1_OC1M_2 | TIM_CCMR1_OC1M_1 | TIM_CCMR1_OC1PE |
                TIM_CCMR1_OC2M_2 | TIM_CCMR1_OC2M_1 | TIM_CCMR1_OC2PE;
  TIM3->CCMR2 = TIM_CCMR2_OC3M_2 | TIM_CCMR2_OC3M_1 | TIM_CCMR2_OC3PE |
                TIM_CCMR2_OC4M_2 | TIM_CCMR2_OC4M_1 | TIM_CCMR2_OC4PE;
  setCompare(0);
  TIM3->EGR = TIM_EGR_UG;
  TIM3->SR = 0;
  TIM3->CCER = TIM_CCER_CC1E | TIM_CCER_CC2E | TIM_CCER_CC3E | TIM_CCER_CC4E;
  configureSignals(GPIO_MODE_AF_PP);
}

static void serviceEsc() {
  const uint32_t now = micros();
  if (uint32_t(now - lastFrameUs) < frameIntervalUs) return;
  lastFrameUs = now;
  if (!sendFrame(false)) timerFault();
  digitalWrite(PC13, controller.ready() ? LOW : HIGH);
}

void setup() {
  usbDebug::begin();
  configureEsc();
  delay(1000);
  imu::begin();
  usbDebug::scanI2c();
  armEsc();
  configureReceiver();
  telemetry::begin();
  lastFrameUs = micros();
}

void loop() {
  pollReceiver();
  const uint32_t nowMs = millis();
  imu::poll(nowMs);
  imu::Sample sample = {};
  const bool valid = imu::readLatest(sample);
  controller.poll(sample, valid, imu::sampleTimeUs(), micros());
  serviceEsc();
  telemetry::publish(nowMs, controller.ready(), controller.failsafe());
  usbDebug::publish(nowMs, controller);
}
