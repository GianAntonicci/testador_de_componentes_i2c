#include "testers/eeprom24c_tester.h"

#include <Arduino.h>
#include <Wire.h>

#include <cstdio>

namespace {

bool pingEeprom(uint8_t addr) {
    Wire1.beginTransmission(addr);
    return Wire1.endTransmission(true) == 0;
}

}  // namespace

const char* Eeprom24cTester::name() const {
    return "AT24Cxx";
}

bool Eeprom24cTester::detect(const I2CScanResult& scan, uint8_t& outAddr) const {
    for (uint8_t i = 0; i < scan.totalCount; ++i) {
        const I2CDeviceInfo& dev = scan.devices[i];
        if (!dev.isOnboard && dev.kind == DeviceKind::EEPROM_24C) {
            outAddr = dev.address;
            return true;
        }
    }
    return false;
}

bool Eeprom24cTester::init(uint8_t addr, LogBuffer& log) {
    reset();
    addr_ = addr;

    uint8_t bytes[4] = {0};
    if (!readSequential4(bytes)) {
        log.add(LogLevel::ERR, "AT24Cxx leitura falhou @ 0x%02X", addr_);
        reset();
        return false;
    }

    for (size_t i = 0; i < 4; ++i) {
        preview_[i] = bytes[i];
    }
    hasReading_ = true;
    ready_ = true;
    lastUpdateMs_ = millis();

    log.add(
        LogLevel::OK,
        "AT24Cxx OK @ 0x%02X: %02X %02X %02X %02X",
        addr_,
        preview_[0],
        preview_[1],
        preview_[2],
        preview_[3]);
    return true;
}

bool Eeprom24cTester::update(uint32_t nowMs, LogBuffer& log) {
    (void)log;
    if (!ready_) {
        return false;
    }

    if (static_cast<int32_t>(nowMs - lastUpdateMs_) < static_cast<int32_t>(UPDATE_INTERVAL_MS)) {
        return true;
    }
    lastUpdateMs_ = nowMs;

    return pingEeprom(addr_);
}

bool Eeprom24cTester::manualTest(LogBuffer& log) {
    if (!ready_) {
        return false;
    }

    uint8_t bytes[4] = {0};
    if (!readSequential4(bytes)) {
        log.add(LogLevel::ERR, "AT24Cxx falha no teste @ 0x%02X", addr_);
        return false;
    }

    for (size_t i = 0; i < 4; ++i) {
        preview_[i] = bytes[i];
    }
    hasReading_ = true;
    lastUpdateMs_ = millis();

    log.add(
        LogLevel::OK,
        "AT24Cxx Read: %02X %02X %02X %02X",
        preview_[0],
        preview_[1],
        preview_[2],
        preview_[3]);
    return true;
}

void Eeprom24cTester::reset() {
    addr_ = 0;
    ready_ = false;
    hasReading_ = false;
    for (uint8_t& b : preview_) {
        b = 0;
    }
    lastUpdateMs_ = 0;
}

bool Eeprom24cTester::isReady() const {
    return ready_;
}

void Eeprom24cTester::formatSummary(char* buf, size_t len) const {
    if (buf == nullptr || len == 0) {
        return;
    }

    if (!ready_ || !hasReading_) {
        std::snprintf(buf, len, "Aguardando AT24Cxx (0x50-57)");
    } else {
        std::snprintf(
            buf,
            len,
            "Read: %02X %02X %02X %02X",
            preview_[0],
            preview_[1],
            preview_[2],
            preview_[3]);
    }
    buf[len - 1] = '\0';
}

bool Eeprom24cTester::readSequential4(uint8_t (&outBytes)[4]) const {
    // Pure current-address sequential read (no address write): 100% non-destructive on both 8-bit and 16-bit EEPROMs.
    const uint8_t received = Wire1.requestFrom(addr_, static_cast<uint8_t>(4));
    if (received != 4) {
        while (Wire1.available()) {
            Wire1.read();
        }
        return false;
    }

    for (size_t i = 0; i < 4; ++i) {
        outBytes[i] = static_cast<uint8_t>(Wire1.read());
    }
    return true;
}
