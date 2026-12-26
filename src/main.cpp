#include <Arduino.h>

#include "board_config.h"
#include "i2c_bus.h"

namespace {

constexpr uint32_t SERIAL_BAUD = 115200;
constexpr uint32_t SCAN_INTERVAL_MS = 2000;

I2CBus i2cBus;
uint32_t lastScanMs = 0;

void printScanResult(const I2CScanResult& res) {
    Serial.printf(
        "[I2C #%lu] Health=%s SDA=%c SCL=%c Total=%u Ext=%u Err=%lu\n",
        static_cast<unsigned long>(res.scanCount),
        I2CBus::healthToString(res.health),
        res.sdaHigh ? 'H' : 'L',
        res.sclHigh ? 'H' : 'L',
        res.totalCount,
        res.externalCount,
        static_cast<unsigned long>(res.errorCount));

    for (uint8_t i = 0; i < res.totalCount; ++i) {
        const I2CDeviceInfo& dev = res.devices[i];
        if (dev.hasChipId) {
            Serial.printf("  - 0x%02X %s (ID=0x%02X)\n", dev.address, dev.name, dev.chipId);
        } else {
            Serial.printf("  - 0x%02X %s\n", dev.address, dev.name);
        }
    }
}

}  // namespace

void setup() {
    pinMode(PIN_TFT_BL, OUTPUT);
    digitalWrite(PIN_TFT_BL, HIGH);

    Serial.begin(SERIAL_BAUD);
    Serial.println("[BOOT] CYD ESP32-S3 I2C Tester ready");

    const BusHealth bootHealth = i2cBus.begin();
    Serial.printf("[BOOT] I2C lines: %s (SDA=%u, SCL=%u)\n",
                  I2CBus::healthToString(bootHealth),
                  PIN_I2C_SDA,
                  PIN_I2C_SCL);

    printScanResult(i2cBus.scan());
    lastScanMs = millis();
}

void loop() {
    const uint32_t now = millis();
    if (now - lastScanMs >= SCAN_INTERVAL_MS) {
        lastScanMs = now;
        printScanResult(i2cBus.scan());
    }
}
