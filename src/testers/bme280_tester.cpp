#include "testers/bme280_tester.h"

#include <Arduino.h>
#include <Wire.h>

#include <cmath>
#include <cstdio>

namespace {

constexpr float TEMP_LOG_DELTA_C = 0.5f;
constexpr float HUM_LOG_DELTA_PCT = 1.0f;

bool pingSensor(uint8_t addr) {
    Wire.beginTransmission(addr);
    return Wire.endTransmission(true) == 0;
}

}  // namespace

const char* BME280Tester::name() const {
    return "BME280";
}

bool BME280Tester::detect(const I2CScanResult& scan, uint8_t& outAddr) const {
    bool foundSecondary = false;

    for (uint8_t i = 0; i < scan.totalCount; ++i) {
        const I2CDeviceInfo& dev = scan.devices[i];
        if (dev.isOnboard || !dev.hasChipId || dev.chipId != CHIP_ID_BME280) {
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

bool BME280Tester::init(uint8_t addr, LogBuffer& log) {
    reset();

    if (!bme_.begin(addr, &Wire)) {
        log.add(LogLevel::ERR, "BME280 init falhou @ 0x%02X", addr);
        return false;
    }

    addr_ = addr;

    float temp = 0.0f;
    float hum = 0.0f;
    if (!readSample(temp, hum)) {
        log.add(LogLevel::ERR, "BME280 leitura inicial falhou @ 0x%02X", addr);
        reset();
        return false;
    }

    tempC_ = temp;
    humidity_ = hum;
    lastLoggedTempC_ = temp;
    lastLoggedHumidity_ = hum;
    hasReading_ = true;
    ready_ = true;
    lastUpdateMs_ = millis();

    log.add(LogLevel::OK, "BME280 OK @ 0x%02X: %.1fC %.1f%%RH", addr_, tempC_, humidity_);
    return true;
}

bool BME280Tester::update(uint32_t nowMs, LogBuffer& log) {
    if (!ready_) {
        return false;
    }

    if (static_cast<int32_t>(nowMs - lastUpdateMs_) < static_cast<int32_t>(UPDATE_INTERVAL_MS)) {
        return true;
    }
    lastUpdateMs_ = nowMs;

    float temp = 0.0f;
    float hum = 0.0f;
    if (!readSample(temp, hum)) {
        return false;
    }

    tempC_ = temp;
    humidity_ = hum;
    hasReading_ = true;

    if (std::fabs(tempC_ - lastLoggedTempC_) >= TEMP_LOG_DELTA_C ||
        std::fabs(humidity_ - lastLoggedHumidity_) >= HUM_LOG_DELTA_PCT) {
        lastLoggedTempC_ = tempC_;
        lastLoggedHumidity_ = humidity_;
        log.add(LogLevel::INFO, "BME280: %.1fC %.1f%%RH", tempC_, humidity_);
    }

    return true;
}

bool BME280Tester::manualTest(LogBuffer& log) {
    if (!ready_) {
        return false;
    }

    float temp = 0.0f;
    float hum = 0.0f;
    if (!readSample(temp, hum)) {
        log.add(LogLevel::ERR, "BME280 falha no teste @ 0x%02X", addr_);
        return false;
    }

    tempC_ = temp;
    humidity_ = hum;
    lastLoggedTempC_ = tempC_;
    lastLoggedHumidity_ = humidity_;
    hasReading_ = true;
    lastUpdateMs_ = millis();

    log.add(LogLevel::OK, "BME280: %.1fC %.1f%%RH", tempC_, humidity_);
    return true;
}

void BME280Tester::reset() {
    addr_ = 0;
    ready_ = false;
    hasReading_ = false;
    tempC_ = 0.0f;
    humidity_ = 0.0f;
    lastLoggedTempC_ = 0.0f;
    lastLoggedHumidity_ = 0.0f;
    lastUpdateMs_ = 0;
}

bool BME280Tester::isReady() const {
    return ready_;
}

void BME280Tester::formatSummary(char* buf, size_t len) const {
    if (buf == nullptr || len == 0) {
        return;
    }

    if (!ready_) {
        std::snprintf(buf, len, "Aguardando BME280 (ID 0x60)");
    } else if (!hasReading_) {
        std::snprintf(buf, len, "BME280 pronto (sem leitura)");
    } else {
        std::snprintf(buf, len, "Temp: %.1fC  Umid: %.1f%%RH", tempC_, humidity_);
    }
    buf[len - 1] = '\0';
}

bool BME280Tester::readSample(float& outTempC, float& outHumidity) {
    // Adafruit_BME280 returns 0-based values on I2C failure instead of NAN, so ping first.
    if (!pingSensor(addr_)) {
        return false;
    }

    const float temp = bme_.readTemperature();
    const float hum = bme_.readHumidity();
    if (std::isnan(temp) || std::isnan(hum)) {
        return false;
    }

    outTempC = temp;
    outHumidity = hum;
    return true;
}
