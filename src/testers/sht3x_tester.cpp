#include "testers/sht3x_tester.h"

#include <Arduino.h>
#include <Wire.h>

#include <cstdio>

namespace {

uint8_t crc8Sht3x(const uint8_t* data, size_t len) {
    uint8_t crc = 0xFF;
    for (size_t i = 0; i < len; ++i) {
        crc ^= data[i];
        for (uint8_t bit = 0; bit < 8; ++bit) {
            if ((crc & 0x80) != 0) {
                crc = static_cast<uint8_t>((crc << 1) ^ 0x31);
            } else {
                crc <<= 1;
            }
        }
    }
    return crc;
}

}  // namespace

const char* Sht3xTester::name() const {
    return "SHT3x";
}

bool Sht3xTester::detect(const I2CScanResult& scan, uint8_t& outAddr) const {
    bool foundSecondary = false;

    for (uint8_t i = 0; i < scan.totalCount; ++i) {
        const I2CDeviceInfo& dev = scan.devices[i];
        if (dev.isOnboard || dev.kind != DeviceKind::SHT3X) {
            continue;
        }
        if (dev.address == ADDR_PRIMARY) {
            outAddr = ADDR_PRIMARY;
            return true;
        }
        if (dev.address == ADDR_SECONDARY) {
            foundSecondary = true;
        }
    }

    if (foundSecondary) {
        outAddr = ADDR_SECONDARY;
        return true;
    }
    return false;
}

bool Sht3xTester::init(uint8_t addr, LogBuffer& log) {
    reset();
    addr_ = addr;

    if (!triggerMeasurement()) {
        log.add(LogLevel::ERR, "SHT3x trigger falhou @ 0x%02X", addr_);
        reset();
        return false;
    }
    delay(MEAS_WAIT_MS);

    float temp = 0.0f;
    float hum = 0.0f;
    if (!readMeasurement(temp, hum)) {
        log.add(LogLevel::ERR, "SHT3x leitura falhou @ 0x%02X", addr_);
        reset();
        return false;
    }

    tempC_ = temp;
    humidity_ = hum;
    hasReading_ = true;
    ready_ = true;
    lastUpdateMs_ = millis();

    log.add(LogLevel::OK, "SHT3x OK @ 0x%02X: %.1fC %.1f%%RH", addr_, tempC_, humidity_);
    return true;
}

bool Sht3xTester::update(uint32_t nowMs, LogBuffer& log) {
    (void)log;
    if (!ready_) {
        return false;
    }

    if (measPending_) {
        if (static_cast<int32_t>(nowMs - measStartMs_) < static_cast<int32_t>(MEAS_WAIT_MS)) {
            return true;
        }
        measPending_ = false;
        float temp = 0.0f;
        float hum = 0.0f;
        if (!readMeasurement(temp, hum)) {
            return false;
        }
        tempC_ = temp;
        humidity_ = hum;
        hasReading_ = true;
        lastUpdateMs_ = nowMs;
        return true;
    }

    if (static_cast<int32_t>(nowMs - lastUpdateMs_) < static_cast<int32_t>(UPDATE_INTERVAL_MS)) {
        return true;
    }

    if (!triggerMeasurement()) {
        return false;
    }
    measPending_ = true;
    measStartMs_ = nowMs;
    return true;
}

bool Sht3xTester::manualTest(LogBuffer& log) {
    if (!ready_) {
        return false;
    }

    measPending_ = false;
    if (!triggerMeasurement()) {
        log.add(LogLevel::ERR, "SHT3x falha no teste @ 0x%02X", addr_);
        return false;
    }
    delay(MEAS_WAIT_MS);

    float temp = 0.0f;
    float hum = 0.0f;
    if (!readMeasurement(temp, hum)) {
        log.add(LogLevel::ERR, "SHT3x falha leitura @ 0x%02X", addr_);
        return false;
    }

    tempC_ = temp;
    humidity_ = hum;
    hasReading_ = true;
    lastUpdateMs_ = millis();
    log.add(LogLevel::OK, "SHT3x: %.1fC %.1f%%RH", tempC_, humidity_);
    return true;
}

void Sht3xTester::reset() {
    addr_ = 0;
    ready_ = false;
    hasReading_ = false;
    measPending_ = false;
    tempC_ = 0.0f;
    humidity_ = 0.0f;
    lastUpdateMs_ = 0;
    measStartMs_ = 0;
}

bool Sht3xTester::isReady() const {
    return ready_;
}

void Sht3xTester::formatSummary(char* buf, size_t len) const {
    if (buf == nullptr || len == 0) {
        return;
    }

    if (!ready_ || !hasReading_) {
        std::snprintf(buf, len, "Aguardando SHT3x (0x44/0x45)");
    } else {
        std::snprintf(buf, len, "Temp: %.1fC  Umid: %.1f%%RH", tempC_, humidity_);
    }
    buf[len - 1] = '\0';
}

bool Sht3xTester::triggerMeasurement() const {
    // High repeatability, clock stretching disabled
    Wire1.beginTransmission(addr_);
    Wire1.write(0x24);
    Wire1.write(0x00);
    return Wire1.endTransmission(true) == 0;
}

bool Sht3xTester::readMeasurement(float& outTempC, float& outHum) const {
    const uint8_t received = Wire1.requestFrom(addr_, static_cast<uint8_t>(6));
    if (received != 6) {
        while (Wire1.available()) {
            Wire1.read();
        }
        return false;
    }

    uint8_t raw[6] = {0};
    for (uint8_t i = 0; i < 6; ++i) {
        raw[i] = static_cast<uint8_t>(Wire1.read());
    }

    if (crc8Sht3x(&raw[0], 2) != raw[2] || crc8Sht3x(&raw[3], 2) != raw[5]) {
        return false;
    }

    const uint16_t rawT = static_cast<uint16_t>((static_cast<uint16_t>(raw[0]) << 8) | raw[1]);
    const uint16_t rawH = static_cast<uint16_t>((static_cast<uint16_t>(raw[3]) << 8) | raw[4]);

    outTempC = -45.0f + (175.0f * static_cast<float>(rawT) / 65535.0f);
    outHum = 100.0f * static_cast<float>(rawH) / 65535.0f;
    return true;
}
