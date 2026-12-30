#include "Mpu6050.h"
#include "Bmp280Compensation.h"
#include "EnvironmentSensors.h"
#include "I2cDiagnostics.h"
#include "MagnetometerCalibration.h"

#include <Arduino.h>

namespace {

constexpr uint32_t sampleIntervalMs = 20;
constexpr uint32_t barometerIntervalMs = 50;
constexpr uint32_t transferTimeoutMs = 10;
constexpr uint32_t retryIntervalMs = 500;
constexpr uint16_t lines = GPIO_PIN_6 | GPIO_PIN_7;
constexpr uint8_t magAddressP = 0x2c;
constexpr uint8_t magAddressL = 0x0d;
constexpr uint8_t magChipIdP = 0x80;

enum class Step : uint8_t {
  ImuProbe, ImuWake, ImuConfigure, ImuEnable, ImuRead,
  BaroProbe, BaroTrim, BaroConfigure, BaroRead,
  MagProbeP, MagSoftResetP, MagAxisSignP, MagRangeP, MagResetPeriodL,
  MagConfigure, MagStatus, MagRead,
};
enum class Transfer : uint8_t { Idle, Pending, Complete, Failed };

struct Device {
  uint8_t address;
  Step firstStep;
  Step step;
  uint32_t scheduledMs;
  uint32_t delayMs;
  bool valid;
};

Device devices[] = {
  {0x68, Step::ImuProbe, Step::ImuProbe, 0, 0, false},
  {0x76, Step::BaroProbe, Step::BaroProbe, 0, 0, false},
  {magAddressP, Step::MagProbeP, Step::MagProbeP, 0, 0, false},
};
constexpr size_t deviceCount = sizeof(devices) / sizeof(devices[0]);
Device &imuDevice = devices[0];
Device &baroDevice = devices[1];
Device &magDevice = devices[2];

I2C_HandleTypeDef bus = {};
volatile Transfer transfer = Transfer::Idle;
Device *active;
size_t nextDevice;
uint32_t startedMs;
bool settling;
uint32_t settleStartedMs;
uint8_t data[24];
uint8_t baroTrim[24];
imu::Sample latestImu = {};
uint32_t imuTimeUs;
environment::BarometerSample latestBaro = {};
environment::MagnetometerSample latestMag = {};
uint32_t lastMagMs;
bool magOverflow;
environment::MagnetometerDiagnostics magDebug = {};

void recordI2cError(const Device &device, const char *error, uint32_t halError = 0) {
  if (&device != &magDevice) return;
  ++magDebug.errors;
  magDebug.lastError = error;
  magDebug.halError = halError;
  switch (device.step) {
    case Step::MagProbeP: magDebug.errorStep = "identify"; break;
    case Step::MagSoftResetP: magDebug.errorStep = "soft_reset"; break;
    case Step::MagAxisSignP: magDebug.errorStep = "axis_sign"; break;
    case Step::MagRangeP: magDebug.errorStep = "range"; break;
    case Step::MagResetPeriodL: magDebug.errorStep = "set_reset"; break;
    case Step::MagConfigure: magDebug.errorStep = "configure"; break;
    case Step::MagStatus: magDebug.errorStep = "status"; break;
    case Step::MagRead: magDebug.errorStep = "axes"; break;
    default: break;
  }
}

void resetBus() {
  HAL_NVIC_DisableIRQ(I2C1_EV_IRQn);
  HAL_NVIC_DisableIRQ(I2C1_ER_IRQn);
  __HAL_RCC_I2C1_FORCE_RESET();
  __HAL_RCC_I2C1_RELEASE_RESET();
  HAL_NVIC_ClearPendingIRQ(I2C1_EV_IRQn);
  HAL_NVIC_ClearPendingIRQ(I2C1_ER_IRQn);

  bus = {};
  bus.Instance = I2C1;
  bus.Init.ClockSpeed = 400000;
  bus.Init.DutyCycle = I2C_DUTYCYCLE_2;
  bus.Init.AddressingMode = I2C_ADDRESSINGMODE_7BIT;
  HAL_I2C_Init(&bus);

  HAL_NVIC_SetPriority(I2C1_EV_IRQn, 5, 0);
  HAL_NVIC_SetPriority(I2C1_ER_IRQn, 5, 0);
  HAL_NVIC_EnableIRQ(I2C1_EV_IRQn);
  HAL_NVIC_EnableIRQ(I2C1_ER_IRQn);
}

void schedule(Device &device, Step next, uint32_t nowMs, uint32_t delayMs = 0) {
  device.step = next;
  device.scheduledMs = nowMs;
  device.delayMs = delayMs;
}

void retry(Device &device, uint32_t nowMs) {
  device.valid = false;
  if (&device == &magDevice) {
    // Alternate models only when initial detection fails. Reinitialize the
    // current model first if an already-identified device has a transfer error.
    if (device.step == Step::MagProbeP || device.step == Step::MagResetPeriodL) {
      device.address = device.address == magAddressP ? magAddressL : magAddressP;
    }
    const Step next = device.address == magAddressP ? Step::MagProbeP : Step::MagResetPeriodL;
    schedule(device, next, nowMs, retryIntervalMs);
    return;
  }
  device.address ^= 1u;
  schedule(device, device.firstStep, nowMs, retryIntervalMs);
}

HAL_StatusTypeDef readRegisters(uint8_t address, uint8_t reg, uint16_t count) {
  return HAL_I2C_Mem_Read_IT(&bus, address << 1, reg, I2C_MEMADD_SIZE_8BIT, data, count);
}

HAL_StatusTypeDef writeRegisters(uint8_t address, uint8_t reg, uint16_t count) {
  return HAL_I2C_Mem_Write_IT(&bus, address << 1, reg, I2C_MEMADD_SIZE_8BIT, data, count);
}

HAL_StatusTypeDef startTransfer(const Device &device) {
  const uint8_t address = device.address;
  switch (device.step) {
    case Step::ImuProbe:
      return readRegisters(address, 0x75, 1);
    case Step::ImuWake:
      data[0] = 0x01; // Wake with gyro PLL clock.
      data[1] = 0x00; // Enable all axes.
      return writeRegisters(address, 0x6b, 2);
    case Step::ImuConfigure:
      data[0] = 0x03; // Low-pass filter.
      data[1] = 0x00; // Gyro ±250 degrees/s.
      data[2] = 0x00; // Accelerometer ±2 g.
      return writeRegisters(address, 0x1a, 3);
    case Step::ImuEnable:
      data[0] = 0x01; // Enable DATA_RDY in INT_STATUS.
      return writeRegisters(address, 0x38, 1);
    case Step::ImuRead:
      return readRegisters(address, 0x3a, 15); // INT_STATUS followed by axes.
    case Step::BaroProbe:
      return readRegisters(address, 0xd0, 1);
    case Step::BaroTrim:
      return readRegisters(address, 0x88, sizeof(baroTrim));
    case Step::BaroConfigure:
      data[0] = 0x2f; // Temperature x1, pressure x4, normal mode.
      return writeRegisters(address, 0xf4, 1);
    case Step::BaroRead:
      return readRegisters(address, 0xf7, 6);
    case Step::MagProbeP:
      magDebug.chipId = 0;
      return readRegisters(address, 0x00, 1);
    case Step::MagSoftResetP:
      data[0] = 0x80;
      return writeRegisters(address, 0x0b, 1);
    case Step::MagAxisSignP:
      data[0] = 0x06; // Axis sign setup from the QMC5883P datasheet.
      return writeRegisters(address, 0x29, 1);
    case Step::MagRangeP:
      data[0] = 0x08; // ±8 G with automatic set/reset.
      return writeRegisters(address, 0x0b, 1);
    case Step::MagResetPeriodL:
      data[0] = 0x01; // Recommended set/reset period.
      return writeRegisters(address, 0x0b, 1);
    case Step::MagConfigure:
      if (address == magAddressP) {
        data[0] = 0x05; // Normal mode, 50 Hz, oversampling 8, no downsampling.
        return writeRegisters(address, 0x0a, 1);
      }
      data[0] = 0x15; // QMC5883L: continuous, 50 Hz, ±8 G, OSR 512.
      return writeRegisters(address, 0x09, 1);
    case Step::MagStatus:
      return readRegisters(address, address == magAddressP ? 0x09 : 0x06, 1);
    case Step::MagRead:
      return readRegisters(address, address == magAddressP ? 0x01 : 0x00, 6);
  }
  return HAL_ERROR;
}

int16_t axis(size_t offset) {
  return static_cast<int16_t>((uint16_t(data[offset]) << 8) | data[offset + 1]);
}

int32_t adc20(size_t offset) {
  return (int32_t(data[offset]) << 12) | (int32_t(data[offset + 1]) << 4) |
         (data[offset + 2] >> 4);
}

void finishTransfer(Device &device, uint32_t nowMs) {
  switch (device.step) {
    case Step::ImuProbe:
      if (data[0] == 0x68) schedule(device, Step::ImuWake, nowMs);
      else retry(device, nowMs);
      break;
    case Step::ImuWake:
      schedule(device, Step::ImuConfigure, nowMs, 100);
      break;
    case Step::ImuConfigure:
      schedule(device, Step::ImuEnable, nowMs);
      break;
    case Step::ImuEnable:
      schedule(device, Step::ImuRead, nowMs);
      break;
    case Step::ImuRead:
      schedule(device, Step::ImuRead, startedMs, 4);
      if (!(data[0] & 1u)) break; // Only feed new conversions to the PID.
      latestImu = {axis(1), axis(3), axis(5), axis(9), axis(11), axis(13)};
      imuTimeUs = micros();
      device.valid = true;
      break;
    case Step::BaroProbe:
      if (data[0] == 0x58) schedule(device, Step::BaroTrim, nowMs);
      else retry(device, nowMs);
      break;
    case Step::BaroTrim:
      for (size_t i = 0; i < sizeof(baroTrim); ++i) baroTrim[i] = data[i];
      schedule(device, Step::BaroConfigure, nowMs);
      break;
    case Step::BaroConfigure:
      schedule(device, Step::BaroRead, nowMs, sampleIntervalMs);
      break;
    case Step::BaroRead:
      device.valid = bmp280::compensate(baroTrim, adc20(0), adc20(3), latestBaro);
      schedule(device, Step::BaroRead, nowMs, barometerIntervalMs);
      break;
    case Step::MagProbeP:
      magDebug.chipId = data[0];
      if (data[0] == magChipIdP) {
        schedule(device, Step::MagSoftResetP, nowMs);
      } else {
        recordI2cError(device, "chip_id");
        retry(device, nowMs);
      }
      break;
    case Step::MagSoftResetP:
      schedule(device, Step::MagAxisSignP, nowMs, 50);
      break;
    case Step::MagAxisSignP:
      schedule(device, Step::MagRangeP, nowMs);
      break;
    case Step::MagRangeP:
    case Step::MagResetPeriodL:
      schedule(device, Step::MagConfigure, nowMs);
      break;
    case Step::MagConfigure:
      schedule(device, Step::MagStatus, nowMs, sampleIntervalMs);
      break;
    case Step::MagStatus:
      magDebug.status = data[0];
      ++magDebug.statusReads;
      if (data[0] & 0x02) device.valid = false; // Magnetic overflow.
      if (data[0] & 0x03) {
        // Drain overflowed readings too, but do not publish them.
        magOverflow = (data[0] & 0x02) != 0;
        schedule(device, Step::MagRead, nowMs);
      } else {
        schedule(device, Step::MagStatus, nowMs, sampleIntervalMs);
      }
      break;
    case Step::MagRead:
      magDebug.raw = {static_cast<int16_t>(bmp280::littleEndian(data)),
                      static_cast<int16_t>(bmp280::littleEndian(data + 2)),
                      static_cast<int16_t>(bmp280::littleEndian(data + 4))};
      ++magDebug.rawReads;
      if (!magOverflow) {
        latestMag = magDebug.raw;
        device.valid = true;
        lastMagMs = nowMs;
      }
      schedule(device, Step::MagStatus, nowMs, sampleIntervalMs);
      break;
  }
}

} // namespace

void imu::begin() {
  __HAL_RCC_GPIOB_CLK_ENABLE();
  __HAL_RCC_I2C1_CLK_ENABLE();
  GPIO_InitTypeDef pins = {};
  pins.Pin = lines; // SCL and SDA; external pull-ups to 3.3 V.
  pins.Mode = GPIO_MODE_AF_OD;
  pins.Speed = GPIO_SPEED_FREQ_HIGH;
  pins.Alternate = GPIO_AF4_I2C1;
  HAL_GPIO_Init(GPIOB, &pins);
  resetBus();
  const uint32_t nowMs = millis();
  for (auto &device : devices) schedule(device, device.firstStep, nowMs);
}

i2cDiagnostics::ScanResult i2cDiagnostics::scanBeforePolling() {
  ScanResult result = {};
  for (uint8_t address = firstAddress; address <= lastAddress; ++address) {
    result.stoppedAt = address;
    if ((bus.Instance->SR2 & I2C_SR2_BUSY) || (GPIOB->IDR & lines) != lines) break;

    // Send START, address and STOP only. No register reads or writes.
    const HAL_StatusTypeDef status = HAL_I2C_IsDeviceReady(&bus, address << 1, 1, 2);
    if (status == HAL_OK) {
      result.addresses[result.count++] = address;
    } else if (status != HAL_ERROR || HAL_I2C_GetError(&bus) != HAL_I2C_ERROR_NONE) {
      break;
    }

    // This HAL reports an ordinary NACK as HAL_ERROR with no error bits.
    if (address == lastAddress) result.complete = true;
  }
  resetBus();
  return result;
}

void imu::poll(uint32_t nowMs) {
  switch (transfer) {
    case Transfer::Pending:
      if (uint32_t(nowMs - startedMs) >= transferTimeoutMs) {
        recordI2cError(*active, "timeout", HAL_I2C_GetError(&bus));
        resetBus();
        retry(*active, nowMs);
        transfer = Transfer::Idle;
      }
      return;
    case Transfer::Failed:
      // Let the peripheral finish its STOP after a NACK before probing again.
      recordI2cError(*active, "transfer", HAL_I2C_GetError(&bus));
      retry(*active, nowMs);
      settling = true;
      settleStartedMs = nowMs;
      transfer = Transfer::Idle;
      return;
    case Transfer::Complete:
      finishTransfer(*active, nowMs);
      transfer = Transfer::Idle;
      return;
    case Transfer::Idle:
      break;
  }

  for (size_t i = 0; i < deviceCount; ++i) {
    const size_t index = (nextDevice + i) % deviceCount;
    Device &device = devices[index];
    if (uint32_t(nowMs - device.scheduledMs) < device.delayMs) continue;

    // Let STOP complete without entering the HAL's blocking BUSY wait.
    if ((bus.Instance->SR2 & I2C_SR2_BUSY) || (GPIOB->IDR & lines) != lines) {
      if (!settling) {
        settling = true;
        settleStartedMs = nowMs;
      }
      if (uint32_t(nowMs - settleStartedMs) < transferTimeoutMs) return;
      recordI2cError(device, "bus_busy");
      resetBus();
      retry(device, nowMs);
      settling = false;
    } else {
      settling = false;
      active = &device;
      startedMs = nowMs;
      transfer = Transfer::Pending;
      if (startTransfer(device) != HAL_OK) {
        recordI2cError(device, "start", HAL_I2C_GetError(&bus));
        resetBus();
        retry(device, nowMs);
        transfer = Transfer::Idle;
      }
    }
    nextDevice = (index + 1) % deviceCount;
    return;
  }
}

uint32_t imu::sampleTimeUs() { return imuTimeUs; }

bool imu::readLatest(Sample &sample) {
  if (!imuDevice.valid) return false;
  sample = latestImu;
  return true;
}

bool environment::readBarometer(BarometerSample &sample) {
  if (!baroDevice.valid) return false;
  sample = latestBaro;
  return true;
}

bool environment::readMagneticField(MagneticField &field, uint32_t nowMs) {
  if (!magDevice.valid || uint32_t(nowMs - lastMagMs) >= 200) return false;
  if (magDevice.address == magAddressP) {
    field = magnetometerCalibration::installedQmc5883p(latestMag);
  } else {
    field = {float(latestMag.x), float(latestMag.y), float(latestMag.z)};
  }
  return true;
}

environment::MagnetometerDiagnostics environment::magnetometerDiagnostics(uint32_t nowMs) {
  auto debug = magDebug;
  debug.address = magDevice.address;
  debug.valid = magDevice.valid && uint32_t(nowMs - lastMagMs) < 200;
  return debug;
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
