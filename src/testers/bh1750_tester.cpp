#include "testers/bh1750_tester.h"

#include <Arduino.h>
#include <Wire.h>

#include <cstdio>

namespace {

constexpr uint8_t CMD_POWER_ON = 0x01;
constexpr uint8_t CMD_CONT_HRES = 0x10;

}  // namespace

const char* Bh1750Tester::name() const {
    return "BH1750";
}

bool Bh1750Tester::detect(const I2CScanResult& scan, uint8_t& outAddr) const {
    bool foundSecondary = false;

    for (uint8_t i = 0; i < scan.totalCount; ++i) {
        const I2CDeviceInfo& dev = scan.devices[i];
        if (dev.isOnboard || dev.kind != DeviceKind::BH1750) {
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

bool Bh1750Tester::init(uint8_t addr, LogBuffer& log) {
    reset();
    addr_ = addr;

    if (!sendCmd(CMD_POWER_ON) || !sendCmd(CMD_CONT_HRES)) {
        log.add(LogLevel::ERR, "BH1750 init falhou @ 0x%02X", addr_);
        reset();
        return false;
    }

    ready_ = true;
    hasReading_ = false;
    lastUpdateMs_ = millis();
    log.add(LogLevel::OK, "BH1750 OK @ 0x%02X", addr_);
    return true;
}

bool Bh1750Tester::update(uint32_t nowMs, LogBuffer& log) {
    (void)log;
    if (!ready_) {
        return false;
    }

    const uint32_t waitMs = hasReading_ ? UPDATE_INTERVAL_MS : 200;
    if (static_cast<int32_t>(nowMs - lastUpdateMs_) < static_cast<int32_t>(waitMs)) {
        return true;
    }
    lastUpdateMs_ = nowMs;

    float lux = 0.0f;
    if (!readLux(lux)) {
        return false;
    }

    lux_ = lux;
    hasReading_ = true;
    return true;
}

bool Bh1750Tester::manualTest(LogBuffer& log) {
    if (!ready_) {
        return false;
    }

    float lux = 0.0f;
    if (!readLux(lux)) {
        log.add(LogLevel::ERR, "BH1750 falha no teste @ 0x%02X", addr_);
        return false;
    }

    lux_ = lux;
    hasReading_ = true;
    lastUpdateMs_ = millis();
    log.add(LogLevel::OK, "BH1750: %.1f lux", lux_);
    return true;
}

void Bh1750Tester::reset() {
    addr_ = 0;
    ready_ = false;
    hasReading_ = false;
    lux_ = 0.0f;
    lastUpdateMs_ = 0;
}

bool Bh1750Tester::isReady() const {
    return ready_;
}

void Bh1750Tester::formatSummary(char* buf, size_t len) const {
    if (buf == nullptr || len == 0) {
        return;
    }

    if (!ready_) {
        std::snprintf(buf, len, "Aguardando BH1750 (0x23/0x5C)");
    } else if (!hasReading_) {
        std::snprintf(buf, len, "BH1750 medindo...");
    } else {
        std::snprintf(buf, len, "Luz: %.1f lux", lux_);
    }
    buf[len - 1] = '\0';
}

bool Bh1750Tester::sendCmd(uint8_t cmd) const {
    Wire1.beginTransmission(addr_);
    Wire1.write(cmd);
    return Wire1.endTransmission(true) == 0;
}

bool Bh1750Tester::readLux(float& outLux) const {
    const uint8_t received = Wire1.requestFrom(addr_, static_cast<uint8_t>(2));
    if (received != 2) {
        while (Wire1.available()) {
            Wire1.read();
        }
        return false;
    }

    const uint8_t msb = static_cast<uint8_t>(Wire1.read());
    const uint8_t lsb = static_cast<uint8_t>(Wire1.read());
    const uint16_t raw = static_cast<uint16_t>((static_cast<uint16_t>(msb) << 8) | lsb);
    outLux = static_cast<float>(raw) / 1.2f;
    return true;
}
