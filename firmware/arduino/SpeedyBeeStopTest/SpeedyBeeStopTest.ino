#include <Arduino.h>

#if !defined(ARDUINO_ARCH_STM32) || !defined(STM32F411xE)
#error "Select STM32 MCU based boards > Generic STM32F4 series > BlackPill F411CE."
#endif

// Bench test only. Remove all propellers before powering the ESC.
constexpr bool runMotorTest = true; // false restores the original STOP-only test.
constexpr uint16_t testThrottle = 100; // DShot command, not a target RPM.
static_assert(testThrottle >= 48 && testThrottle <= 128, "Bench test throttle out of range");
constexpr uint16_t signalA = GPIO_PIN_6 | GPIO_PIN_7; // S1, S2: PA6, PA7
constexpr uint16_t signalB = GPIO_PIN_0 | GPIO_PIN_1; // S3, S4: PB0, PB1
constexpr uint32_t frameIntervalUs = 2000;
constexpr uint32_t armingFrames = runMotorTest ? 2500 : 5000; // 5 s / 10 s
constexpr uint32_t motorFrames = 5000;                      // 10 s on all channels
constexpr uint32_t finalStopFrames = 500;                   // 1 s
constexpr uint32_t bitsPerFrame = 16;
uint32_t zeroHighTicks;
uint32_t oneHighTicks;
uint32_t timeoutCycles;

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

static bool sendFrame(uint16_t packet) {
  // With CCR preloads, the first period is LOW. The next 16 periods
  // encode the same packet on all four channels.
  const bool isStop = packet == 0;
  const uint32_t irqState = __get_PRIMASK();
  __disable_irq();
  const uint32_t started = DWT->CYCCNT;
  setCompare((packet & 0x8000u) ? oneHighTicks : zeroHighTicks);
  TIM3->CR1 = TIM_CR1_URS | TIM_CR1_ARPE | TIM_CR1_CEN;

  bool ok = true;
  for (uint32_t bit = 0; bit < bitsPerFrame; ++bit) {
    if (!waitForOverflow(started)) {
      ok = false;
      break;
    }
    if (!isStop && bit + 1u < bitsPerFrame) {
      packet <<= 1u;
      setCompare((packet & 0x8000u) ? oneHighTicks : zeroHighTicks);
    }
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

static void sendFrames(uint32_t count, uint16_t packet, bool blink) {
  for (uint32_t frame = 0; frame < count; ++frame) {
    const uint32_t started = micros();
    if (blink && (frame % 250u) == 0u) {
      digitalWrite(PC13, (frame / 250u) % 2u == 0u ? LOW : HIGH);
    }
    if (!sendFrame(packet)) {
      // Permanent fast blinking on failure. Signal pins stay LOW.
      for (;;) {
        digitalWrite(PC13, LOW);
        delay(100);
        digitalWrite(PC13, HIGH);
        delay(100);
      }
    }
    while (uint32_t(micros() - started) < frameIntervalUs) {}
  }
}

void setup() {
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

  delay(1000);
  sendFrames(armingFrames, makePacket(0), true);
  if (runMotorTest) {
    digitalWrite(PC13, LOW);
    sendFrames(motorFrames, makePacket(testThrottle), false);
    digitalWrite(PC13, HIGH);
    sendFrames(finalStopFrames, makePacket(0), false);
  }

  stopOutputs();
  digitalWrite(PC13, LOW); // Solid LED: test finished, no more frames.
}

void loop() {
  delay(1000);
}
