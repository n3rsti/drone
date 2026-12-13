#include "Mpu6050.h"

#include <Arduino.h>

namespace {

constexpr uint8_t whoAmI = 0x75;
constexpr uint8_t powerManagement = 0x6b;
constexpr uint8_t filterConfig = 0x1a;
constexpr uint8_t firstAxis = 0x3b;
constexpr uint32_t sampleIntervalMs = 20;
constexpr uint32_t transferTimeoutMs = 10;
constexpr uint32_t retryIntervalMs = 500;

enum class Step : uint8_t { Probe, Wake, Configure, Read };
enum class Transfer : uint8_t { Idle, Pending, Complete, Failed };

I2C_HandleTypeDef bus = {};
volatile Transfer transfer = Transfer::Idle;
Step step = Step::Probe;
uint16_t address = 0x68;
uint32_t lastActionMs;
uint32_t waitMs;
uint8_t data[14];
imu::Sample latest = {};
bool sampleValid;

void resetBus() {
  HAL_NVIC_DisableIRQ(I2C1_EV_IRQn);
  HAL_NVIC_DisableIRQ(I2C1_ER_IRQn);
  __HAL_RCC_I2C1_FORCE_RESET();
  __HAL_RCC_I2C1_RELEASE_RESET();
  HAL_NVIC_ClearPendingIRQ(I2C1_EV_IRQn);
  HAL_NVIC_ClearPendingIRQ(I2C1_ER_IRQn);

  bus = {};
  bus.Instance = I2C1;
  bus.Init.ClockSpeed = 100000;
  bus.Init.DutyCycle = I2C_DUTYCYCLE_2;
  bus.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
  HAL_I2C_Init(&bus);

  HAL_NVIC_SetPriority(I2C1_EV_IRQn, 5, 0);
  HAL_NVIC_SetPriority(I2C1_ER_IRQn, 5, 0);
  HAL_NVIC_EnableIRQ(I2C1_EV_IRQn);
  HAL_NVIC_EnableIRQ(I2C1_ER_IRQn);
}

void schedule(Step next, uint32_t nowMs, uint32_t delayMs = 0) {
  transfer = Transfer::Idle;
  step = next;
  lastActionMs = nowMs;
  waitMs = delayMs;
}

void retry(uint32_t nowMs) {
  sampleValid = false;
  address = address == 0x68 ? 0x69 : 0x68;
  schedule(Step::Probe, nowMs, retryIntervalMs);
}

HAL_StatusTypeDef readRegisters(uint8_t reg, uint16_t count) {
  return HAL_I2C_Mem_Read_IT(&bus, address << 1, reg, I2C_MEMADD_SIZE_8BIT, data, count);
}

HAL_StatusTypeDef writeRegisters(uint8_t reg, uint16_t count) {
  return HAL_I2C_Mem_Write_IT(&bus, address << 1, reg, I2C_MEMADD_SIZE_8BIT, data, count);
}

HAL_StatusTypeDef startTransfer() {
  switch (step) {
    case Step::Probe:
      return readRegisters(whoAmI, 1);
    case Step::Wake:
      data[0] = 0x01; // Wake with gyro PLL clock.
      data[1] = 0x00; // Enable all axes.
      return writeRegisters(powerManagement, 2);
    case Step::Configure:
      data[0] = 0x03; // Low-pass filter.
      data[1] = 0x00; // Gyro ±250 degrees/s.
      data[2] = 0x00; // Accelerometer ±2 g.
      return writeRegisters(filterConfig, 3);
    case Step::Read:
      return readRegisters(firstAxis, sizeof(data));
  }
  return HAL_ERROR;
}

int16_t axis(size_t offset) {
  return static_cast<int16_t>((uint16_t(data[offset]) << 8) | data[offset + 1]);
}

void finishTransfer(uint32_t nowMs) {
  switch (step) {
    case Step::Probe:
      if (data[0] == 0x68) schedule(Step::Wake, nowMs);
      else retry(nowMs);
      break;
    case Step::Wake:
      schedule(Step::Configure, nowMs, 100);
      break;
    case Step::Configure:
      schedule(Step::Read, nowMs);
      break;
    case Step::Read:
      // Bytes 6 and 7 hold temperature, not an axis.
      latest = {axis(0), axis(2), axis(4), axis(8), axis(10), axis(12)};
      sampleValid = true;
      schedule(Step::Read, nowMs, sampleIntervalMs);
      break;
  }
}

} // namespace

void imu::begin() {
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_I2C1_CLK_ENABLE();
  GPIO_InitTypeDef pins = {};
  pins.Pin = GPIO_PIN_6 | GPIO_PIN_7; // SCL and SDA; external pull-ups to 3.3 V.
  pins.Mode = GPIO_MODE_AF_OD;
  pins.Speed = GPIO_SPEED_FREQ_HIGH;
  pins.Alternate = GPIO_AF4_I2C1;
  HAL_GPIO_Init(GPIOB, &pins);
  resetBus();
  schedule(Step::Probe, millis());
}

void imu::poll(uint32_t nowMs) {
  switch (transfer) {
    case Transfer::Pending:
      if (uint32_t(nowMs - lastActionMs) >= transferTimeoutMs) {
        resetBus();
        retry(nowMs);
      }
      return;
    case Transfer::Failed:
      // Let the peripheral finish its STOP after a NACK before probing again.
      retry(nowMs);
      return;
    case Transfer::Complete:
      finishTransfer(nowMs);
      return;
    case Transfer::Idle:
      break;
  }

  if (uint32_t(nowMs - lastActionMs) < waitMs) return;
  // The HAL interrupt API waits on BUSY before starting. Never call it on a stuck bus.
  if ((bus.Instance->SR2 & I2C_SR2_BUSY) ||
      (GPIOB->IDR & (GPIO_PIN_6 | GPIO_PIN_7)) != (GPIO_PIN_6 | GPIO_PIN_7)) {
    resetBus();
    retry(nowMs);
    return;
  }
  lastActionMs = nowMs;
  transfer = Transfer::Pending;
  if (startTransfer() != HAL_OK) {
    resetBus();
    retry(nowMs);
  }
}

bool imu::readLatest(Sample &sample) {
  if (!sampleValid) return false;
  sample = latest;
  return true;
}

extern "C" void I2C1_EV_IRQHandler() { HAL_I2C_EV_IRQHandler(&bus); }
extern "C" void I2C1_ER_IRQHandler() { HAL_I2C_ER_IRQHandler(&bus); }

extern "C" void HAL_I2C_MemRxCpltCallback(I2C_HandleTypeDef *handle) {
  if (handle == &bus) transfer = Transfer::Complete;
}

extern "C" void HAL_I2C_MemTxCpltCallback(I2C_HandleTypeDef *handle) {
  if (handle == &bus) transfer = Transfer::Complete;
}

extern "C" void HAL_I2C_ErrorCallback(I2C_HandleTypeDef *handle) {
  if (handle == &bus) transfer = Transfer::Failed;
}
