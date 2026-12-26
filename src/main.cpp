#include <Arduino.h>

#include "board_config.h"
#include "i2c_bus.h"
#include "log_buffer.h"
#include "ui_manager.h"

namespace {

constexpr uint32_t SERIAL_BAUD = 115200;
constexpr uint32_t SCAN_INTERVAL_MS = 2000;

I2CBus i2cBus;
LogBuffer logBuffer;
UiManager uiManager;

uint32_t lastScanMs = 0;
BusHealth prevHealth = BusHealth::NO_DEVICES;
uint8_t prevExternalCount = 0xFF;

LogLevel healthToLogLevel(BusHealth health) {
    switch (health) {
        case BusHealth::OK:
            return LogLevel::OK;
        case BusHealth::NO_DEVICES:
            return LogLevel::WARN;
        case BusHealth::SHORT_SDA:
        case BusHealth::SHORT_SCL:
        case BusHealth::SHORT_BOTH:
        case BusHealth::BUS_ERROR:
            return LogLevel::ERR;
    }
    return LogLevel::INFO;
}

void logScanSummary(const I2CScanResult& res, bool forceLog) {
    const bool stateChanged =
        forceLog || (res.health != prevHealth) || (res.externalCount != prevExternalCount);

    if (!stateChanged) {
        return;
    }

    prevHealth = res.health;
    prevExternalCount = res.externalCount;

    logBuffer.add(
        healthToLogLevel(res.health),
        "Scan #%lu: %s (%u ext/%u tot)",
        static_cast<unsigned long>(res.scanCount),
        I2CBus::healthToString(res.health),
        res.externalCount,
        res.totalCount);

    for (uint8_t i = 0; i < res.totalCount; ++i) {
        const I2CDeviceInfo& dev = res.devices[i];
        if (dev.isOnboard) {
            continue;
        }
        if (dev.hasChipId) {
            logBuffer.add(LogLevel::INFO, "0x%02X %s [ID:%02X]", dev.address, dev.name, dev.chipId);
        } else {
            logBuffer.add(LogLevel::INFO, "0x%02X %s", dev.address, dev.name);
        }
    }
}

}  // namespace

void setup() {
    Serial.begin(SERIAL_BAUD);

    uiManager.begin();
    logBuffer.add(LogLevel::INFO, "CYD ESP32-S3 I2C Tester boot");

    const BusHealth bootHealth = i2cBus.begin();
    logBuffer.add(
        healthToLogLevel(bootHealth),
        "I2C SDA=%u SCL=%u: %s",
        PIN_I2C_SDA,
        PIN_I2C_SCL,
        I2CBus::healthToString(bootHealth));

    const I2CScanResult& scan = i2cBus.scan();
    logScanSummary(scan, true);
    uiManager.renderIfNeeded(scan, logBuffer, nullptr, 0);

    lastScanMs = millis();
}

void loop() {
    const uint32_t now = millis();
    if (now - lastScanMs >= SCAN_INTERVAL_MS) {
        lastScanMs = now;
        const I2CScanResult& scan = i2cBus.scan();
        logScanSummary(scan, false);
    }

    uiManager.renderIfNeeded(i2cBus.lastResult(), logBuffer, nullptr, 0);
}
