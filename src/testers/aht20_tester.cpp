#include "testers/aht20_tester.h"

#include <Arduino.h>
#include <Wire.h>

#include <cstdio>

namespace {

constexpr uint8_t STATUS_BUSY_MASK = 0x80;
constexpr uint8_t STATUS_CALIB_MASK = 0x08;

}  // namespace

const char* Aht20Tester::name() const {
    return "AHT10/20";
}

bool Aht20Tester::detect(const I2CScanResult& scan, uint8_t& outAddr) const {
    for (uint8_t i = 0; i < scan.totalCount; ++i) {
        const I2CDeviceInfo& dev = scan.devices[i];
        if (!dev.isOnboard && dev.kind == DeviceKind::AHT20) {
            outAddr = dev.address;
            return true;
        }
    }
    return false;
}

bool Aht20Tester::init(uint8_t addr, LogBuffer& log) {
    reset();
    addr_ = addr;

    if (!ensureCalibrated()) {
        log.add(LogLevel::ERR, "AHT20 calib falhou @ 0x%02X", addr_);
        reset();
        return false;
    }

    if (!triggerMeasurement()) {
        log.add(LogLevel::ERR, "AHT20 trigger falhou @ 0x%02X", addr_);
        reset();
        return false;
    }
    delay(MEAS_WAIT_MS);

    float temp = 0.0f;
    float hum = 0.0f;
    if (!readMeasurement(temp, hum)) {
        log.add(LogLevel::ERR, "AHT20 leitura falhou @ 0x%02X", addr_);
        reset();
        return false;
    }

    tempC_ = temp;
    humidity_ = hum;
    hasReading_ = true;
    ready_ = true;
    lastUpdateMs_ = millis();

    log.add(LogLevel::OK, "AHT20 OK @ 0x%02X: %.1fC %.1f%%RH", addr_, tempC_, humidity_);
    return true;
}

bool Aht20Tester::update(uint32_t nowMs, LogBuffer& log) {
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

bool Aht20Tester::manualTest(LogBuffer& log) {
    if (!ready_) {
        return false;
    }

    measPending_ = false;
    if (!triggerMeasurement()) {
        log.add(LogLevel::ERR, "AHT20 falha no teste @ 0x%02X", addr_);
        return false;
    }
    delay(MEAS_WAIT_MS);

    float temp = 0.0f;
    float hum = 0.0f;
    if (!readMeasurement(temp, hum)) {
        log.add(LogLevel::ERR, "AHT20 falha leitura @ 0x%02X", addr_);
        return false;
    }

    tempC_ = temp;
    humidity_ = hum;
    hasReading_ = true;
    lastUpdateMs_ = millis();
    log.add(LogLevel::OK, "AHT20: %.1fC %.1f%%RH", tempC_, humidity_);
    return true;
}

void Aht20Tester::reset() {
    addr_ = 0;
    ready_ = false;
    hasReading_ = false;
    measPending_ = false;
    tempC_ = 0.0f;
    humidity_ = 0.0f;
    lastUpdateMs_ = 0;
    measStartMs_ = 0;
}

bool Aht20Tester::isReady() const {
    return ready_;
}

void Aht20Tester::formatSummary(char* buf, size_t len) const {
    if (buf == nullptr || len == 0) {
        return;
    }

    if (!ready_ || !hasReading_) {
        std::snprintf(buf, len, "Aguardando AHT10/20 (0x38)");
    } else {
        std::snprintf(buf, len, "Temp: %.1fC  Umid: %.1f%%RH", tempC_, humidity_);
    }
    buf[len - 1] = '\0';
}

bool Aht20Tester::readStatus(uint8_t& outStatus) const {
    const uint8_t received = Wire1.requestFrom(addr_, static_cast<uint8_t>(1));
    if (received != 1 || !Wire1.available()) {
        while (Wire1.available()) {
            Wire1.read();
        }
        return false;
    }
    outStatus = static_cast<uint8_t>(Wire1.read());
    return true;
}

bool Aht20Tester::ensureCalibrated() const {
    uint8_t status = 0;
    if (!readStatus(status)) {
        return false;
    }
    if ((status & STATUS_CALIB_MASK) != 0) {
        return true;
    }

    // AHT20 init command (0xBE 0x08 0x00); fall back to AHT10 (0xE1 0x08 0x00)
    Wire1.beginTransmission(addr_);
    Wire1.write(0xBE);
    Wire1.write(0x08);
    Wire1.write(0x00);
    if (Wire1.endTransmission(true) != 0) {
        Wire1.beginTransmission(addr_);
        Wire1.write(0xE1);
        Wire1.write(0x08);
        Wire1.write(0x00);
        if (Wire1.endTransmission(true) != 0) {
            return false;
        }
    }
    delay(10);
    return readStatus(status);
}

bool Aht20Tester::triggerMeasurement() const {
    Wire1.beginTransmission(addr_);
    Wire1.write(0xAC);
    Wire1.write(0x33);
    Wire1.write(0x00);
    return Wire1.endTransmission(true) == 0;
}

bool Aht20Tester::readMeasurement(float& outTempC, float& outHum) const {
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

    if ((raw[0] & STATUS_BUSY_MASK) != 0) {
        return false;
    }

    const uint32_t rawH = (static_cast<uint32_t>(raw[1]) << 12) |
                          (static_cast<uint32_t>(raw[2]) << 4) |
                          (static_cast<uint32_t>(raw[3]) >> 4);
    const uint32_t rawT = ((static_cast<uint32_t>(raw[3]) & 0x0F) << 16) |
                          (static_cast<uint32_t>(raw[4]) << 8) |
                          static_cast<uint32_t>(raw[5]);

    outHum = (static_cast<float>(rawH) * 100.0f) / 1048576.0f;
    outTempC = ((static_cast<float>(rawT) * 200.0f) / 1048576.0f) - 50.0f;
    return true;
}
