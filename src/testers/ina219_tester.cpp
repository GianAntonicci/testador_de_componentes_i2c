#include "testers/ina219_tester.h"

#include <Arduino.h>
#include <Wire.h>

#include <cstdio>

namespace {

constexpr uint8_t REG_CONFIG = 0x00;
constexpr uint8_t REG_SHUNT_V = 0x01;
constexpr uint8_t REG_BUS_V = 0x02;
constexpr uint16_t CONFIG_DEFAULT = 0x399F;  // 32V range, /8 PGA, 12-bit, continuous

}  // namespace

const char* Ina219Tester::name() const {
    return "INA219";
}

bool Ina219Tester::detect(const I2CScanResult& scan, uint8_t& outAddr) const {
    for (uint8_t i = 0; i < scan.totalCount; ++i) {
        const I2CDeviceInfo& dev = scan.devices[i];
        if (!dev.isOnboard && dev.kind == DeviceKind::INA219) {
            outAddr = dev.address;
            return true;
        }
    }
    return false;
}

bool Ina219Tester::init(uint8_t addr, LogBuffer& log) {
    reset();
    addr_ = addr;

    if (!writeReg16(REG_CONFIG, CONFIG_DEFAULT)) {
        log.add(LogLevel::ERR, "INA219 config falhou @ 0x%02X", addr_);
        reset();
        return false;
    }

    float busV = 0.0f;
    float currentMa = 0.0f;
    if (!readSample(busV, currentMa)) {
        log.add(LogLevel::ERR, "INA219 leitura falhou @ 0x%02X", addr_);
        reset();
        return false;
    }

    busVolts_ = busV;
    currentMa_ = currentMa;
    hasReading_ = true;
    ready_ = true;
    lastUpdateMs_ = millis();

    log.add(LogLevel::OK, "INA219 OK @ 0x%02X: %.2fV %.1fmA", addr_, busVolts_, currentMa_);
    return true;
}

bool Ina219Tester::update(uint32_t nowMs, LogBuffer& log) {
    (void)log;
    if (!ready_) {
        return false;
    }

    if (static_cast<int32_t>(nowMs - lastUpdateMs_) < static_cast<int32_t>(UPDATE_INTERVAL_MS)) {
        return true;
    }
    lastUpdateMs_ = nowMs;

    float busV = 0.0f;
    float currentMa = 0.0f;
    if (!readSample(busV, currentMa)) {
        return false;
    }

    busVolts_ = busV;
    currentMa_ = currentMa;
    hasReading_ = true;
    return true;
}

bool Ina219Tester::manualTest(LogBuffer& log) {
    if (!ready_) {
        return false;
    }

    float busV = 0.0f;
    float currentMa = 0.0f;
    if (!readSample(busV, currentMa)) {
        log.add(LogLevel::ERR, "INA219 falha no teste @ 0x%02X", addr_);
        return false;
    }

    busVolts_ = busV;
    currentMa_ = currentMa;
    hasReading_ = true;
    lastUpdateMs_ = millis();
    log.add(LogLevel::OK, "INA219: %.2fV %.1fmA", busVolts_, currentMa_);
    return true;
}

void Ina219Tester::reset() {
    addr_ = 0;
    ready_ = false;
    hasReading_ = false;
    busVolts_ = 0.0f;
    currentMa_ = 0.0f;
    lastUpdateMs_ = 0;
}

bool Ina219Tester::isReady() const {
    return ready_;
}

void Ina219Tester::formatSummary(char* buf, size_t len) const {
    if (buf == nullptr || len == 0) {
        return;
    }

    if (!ready_ || !hasReading_) {
        std::snprintf(buf, len, "Aguardando INA219 (0x40-45)");
    } else {
        std::snprintf(buf, len, "Bus: %.2fV  I: %.1fmA", busVolts_, currentMa_);
    }
    buf[len - 1] = '\0';
}

bool Ina219Tester::writeReg16(uint8_t reg, uint16_t val) const {
    Wire1.beginTransmission(addr_);
    Wire1.write(reg);
    Wire1.write(static_cast<uint8_t>(val >> 8));
    Wire1.write(static_cast<uint8_t>(val & 0xFF));
    return Wire1.endTransmission(true) == 0;
}

bool Ina219Tester::readReg16(uint8_t reg, uint16_t& outVal) const {
    Wire1.beginTransmission(addr_);
    Wire1.write(reg);
    if (Wire1.endTransmission(true) != 0) {
        return false;
    }

    const uint8_t received = Wire1.requestFrom(addr_, static_cast<uint8_t>(2));
    if (received != 2) {
        while (Wire1.available()) {
            Wire1.read();
        }
        return false;
    }

    const uint8_t msb = static_cast<uint8_t>(Wire1.read());
    const uint8_t lsb = static_cast<uint8_t>(Wire1.read());
    outVal = static_cast<uint16_t>((static_cast<uint16_t>(msb) << 8) | lsb);
    return true;
}

bool Ina219Tester::readSample(float& outBusV, float& outCurrentMa) const {
    uint16_t rawBus = 0;
    uint16_t rawShunt = 0;
    if (!readReg16(REG_BUS_V, rawBus) || !readReg16(REG_SHUNT_V, rawShunt)) {
        return false;
    }

    outBusV = static_cast<float>((rawBus >> 3) * 4U) / 1000.0f;
    // Shunt LSB = 10uV (0.01mV). Assuming standard 0.1 ohm shunt: I(mA) = Vshunt(mV) / 0.1 = raw * 0.1
    outCurrentMa = static_cast<float>(static_cast<int16_t>(rawShunt)) * 0.1f;
    return true;
}
