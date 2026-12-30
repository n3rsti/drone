#include "UsbDebug.h"
#include "FlightControl.h"

#include <Arduino.h>

#if defined(USBCON) && defined(USBD_USE_CDC)
#include <USBSerial.h>
#include <stdio.h>
#include <usbd_cdc_if.h>

#include "EnvironmentSensors.h"
#include "I2cDiagnostics.h"
#include "Mpu6050.h"

namespace {
i2cDiagnostics::ScanResult scan = {};
bool scanAvailable;
}
#endif

void usbDebug::begin() {
#if defined(USBCON) && defined(USBD_USE_CDC)
  SerialUSB.begin();
#endif
}

void usbDebug::scanI2c() {
#if defined(USBCON) && defined(USBD_USE_CDC)
  scan = i2cDiagnostics::scanBeforePolling();
  scanAvailable = true;
#endif
}

void usbDebug::publish(uint32_t nowMs, const flight::Controller &fc) {
#if defined(USBCON) && defined(USBD_USE_CDC)
  static uint32_t lastMs;
  static char line[480];
  static size_t sent;
  static size_t size;
  static size_t scanLine;
  if (!CDC_connected()) {
    size = sent = 0;
    scanLine = 0;
    return;
  }
  if (sent < size) {
    // The CDC queue is smaller than a full line. Write only what fits now.
    const int space = SerialUSB.availableForWrite();
    if (space > 0) {
      const size_t remaining = size - sent;
      const size_t chunk = remaining < size_t(space) ? remaining : size_t(space);
      sent += SerialUSB.write(reinterpret_cast<const uint8_t *>(line + sent), chunk);
    }
    return;
  }
  if (scanAvailable && scanLine <= scan.count) {
    const int length = scanLine == 0
        ? snprintf(line, sizeof(line), "# i2c_scan complete=%u found=%u last=0x%02X\r\n",
                   unsigned(scan.complete), unsigned(scan.count), unsigned(scan.stoppedAt))
        : snprintf(line, sizeof(line), "# i2c_addr=0x%02X\r\n",
                   unsigned(scan.addresses[scanLine - 1]));
    ++scanLine;
    if (length > 0 && size_t(length) < sizeof(line)) {
      sent = 0;
      size = size_t(length);
    }
    return;
  }
  if (uint32_t(nowMs - lastMs) < 500) return;
  lastMs = nowMs;

  const auto mag = environment::magnetometerDiagnostics(nowMs);
  imu::Sample imuSample = {};
  const bool imuOk = imu::readLatest(imuSample);
  environment::BarometerSample barometer = {};
  const bool baroOk = environment::readBarometer(barometer);
  const int length = snprintf(
      line, sizeof(line),
      "# t=%lu imu_ok=%u baro_ok=%u pressure_pa=%lu mag_addr=0x%02X p_chip_id=0x%02X mag_ok=%u "
      "status=0x%02X status_reads=%lu raw_reads=%lu mx=%d my=%d mz=%d "
      "errors=%lu last_error=%s error_step=%s hal=0x%lX\r\n",
      static_cast<unsigned long>(nowMs), unsigned(imuOk), unsigned(baroOk),
      static_cast<unsigned long>(barometer.pressurePa), unsigned(mag.address), unsigned(mag.chipId),
      unsigned(mag.valid), unsigned(mag.status), static_cast<unsigned long>(mag.statusReads),
      static_cast<unsigned long>(mag.rawReads), int(mag.raw.x), int(mag.raw.y), int(mag.raw.z),
      static_cast<unsigned long>(mag.errors), mag.lastError ? mag.lastError : "-",
      mag.errorStep ? mag.errorStep : "-", static_cast<unsigned long>(mag.halError));
  if (length > 0 && size_t(length) < sizeof(line)) {
    sent = 0;
    size = size_t(length);
    const auto &rc = fc.channels();
    const int extra = snprintf(line + size, sizeof(line) - size,
        "# flight calibrated=%d armed=%d rc=%d,%d,%d,%d,%d roll_deg=%d pitch_deg=%d motors=%d,%d,%d,%d\r\n",
        fc.imuReady(), fc.ready(), rc.roll, rc.pitch, rc.throttle, rc.yaw, rc.arm,
        int(fc.rollDegrees()), int(fc.pitchDegrees()),
        fc.output(0), fc.output(1), fc.output(2), fc.output(3));
    if (extra > 0 && size_t(extra) < sizeof(line) - size) size += size_t(extra);
  }
#else
  (void)nowMs;
  (void)fc;
#endif
}
