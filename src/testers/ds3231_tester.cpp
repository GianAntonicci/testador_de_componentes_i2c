#include "testers/ds3231_tester.h"

#include <Arduino.h>
#include <Wire.h>

#include <cstdio>

namespace {

constexpr uint8_t REG_TIME_START = 0x00;
constexpr uint8_t REG_TEMP_MSB = 0x11;

bool readRegs(uint8_t addr, uint8_t reg, uint8_t* buf, size_t len) {
    Wire1.beginTransmission(addr);
    Wire1.write(reg);
    if (Wire1.endTransmission(true) != 0) {
        return false;
    }

    const uint8_t received = Wire1.requestFrom(addr, static_cast<uint8_t>(len));
    if (received != len) {
        while (Wire1.available()) {
            Wire1.read();
        }
        return false;
    }

    for (size_t i = 0; i < len; ++i) {
        if (!Wire1.available()) {
            return false;
        }
        buf[i] = static_cast<uint8_t>(Wire1.read());
    }
    return true;
}

uint8_t bcdToDec(uint8_t val) {
    return static_cast<uint8_t>(((val >> 4) * 10) + (val & 0x0F));
}

}  // namespace

const char* Ds3231Tester::name() const {
    return "DS3231 RTC";
}

bool Ds3231Tester::detect(const I2CScanResult& scan, uint8_t& outAddr) const {
    for (uint8_t i = 0; i < scan.totalCount; ++i) {
        const I2CDeviceInfo& dev = scan.devices[i];
        if (!dev.isOnboard && dev.kind == DeviceKind::DS3231) {
            outAddr = dev.address;
            return true;
        }
    }
    return false;
}

bool Ds3231Tester::init(uint8_t addr, LogBuffer& log) {
    reset();
    addr_ = addr;

    if (!readSample()) {
        log.add(LogLevel::ERR, "DS3231 leitura falhou @ 0x%02X", addr_);
        reset();
        return false;
    }

    hasReading_ = true;
    ready_ = true;
    lastUpdateMs_ = millis();

    log.add(
        LogLevel::OK,
        "DS3231 OK @ 0x%02X: %02u:%02u:%02u %.1fC",
        addr_,
        hour_,
        minute_,
        second_,
        tempC_);
    return true;
}

bool Ds3231Tester::update(uint32_t nowMs, LogBuffer& log) {
    (void)log;
    if (!ready_) {
        return false;
    }

    if (static_cast<int32_t>(nowMs - lastUpdateMs_) < static_cast<int32_t>(UPDATE_INTERVAL_MS)) {
        return true;
    }
    lastUpdateMs_ = nowMs;

    if (!readSample()) {
        return false;
    }
    hasReading_ = true;
    return true;
}

bool Ds3231Tester::manualTest(LogBuffer& log) {
    if (!ready_) {
        return false;
    }

    if (!readSample()) {
        log.add(LogLevel::ERR, "DS3231 falha no teste @ 0x%02X", addr_);
        return false;
    }

    hasReading_ = true;
    lastUpdateMs_ = millis();
    log.add(
        LogLevel::OK,
        "DS3231: %02u/%02u/20%02u %02u:%02u:%02u %.1fC",
        day_,
        month_,
        year_,
        hour_,
        minute_,
        second_,
        tempC_);
    return true;
}

void Ds3231Tester::reset() {
    addr_ = 0;
    ready_ = false;
    hasReading_ = false;
    hour_ = 0;
    minute_ = 0;
    second_ = 0;
    day_ = 1;
    month_ = 1;
    year_ = 0;
    tempC_ = 0.0f;
    lastUpdateMs_ = 0;
}

bool Ds3231Tester::isReady() const {
    return ready_;
}

void Ds3231Tester::formatSummary(char* buf, size_t len) const {
    if (buf == nullptr || len == 0) {
        return;
    }

    if (!ready_ || !hasReading_) {
        std::snprintf(buf, len, "Aguardando DS3231 (0x68)");
    } else {
        std::snprintf(buf, len, "%02u:%02u:%02u  Temp: %.1fC", hour_, minute_, second_, tempC_);
    }
    buf[len - 1] = '\0';
}

bool Ds3231Tester::readSample() {
    uint8_t timeRaw[7] = {0};
    if (!readRegs(addr_, REG_TIME_START, timeRaw, sizeof(timeRaw))) {
        return false;
    }

    uint8_t tempRaw[2] = {0};
    if (!readRegs(addr_, REG_TEMP_MSB, tempRaw, sizeof(tempRaw))) {
        return false;
    }

    second_ = bcdToDec(timeRaw[0] & 0x7F);
    minute_ = bcdToDec(timeRaw[1] & 0x7F);
    if ((timeRaw[2] & 0x40) != 0) {
        // 12-hour mode
        uint8_t h12 = bcdToDec(timeRaw[2] & 0x1F);
        const bool pm = (timeRaw[2] & 0x20) != 0;
        if (h12 == 12) {
            h12 = 0;
        }
        hour_ = pm ? static_cast<uint8_t>(h12 + 12) : h12;
    } else {
        hour_ = bcdToDec(timeRaw[2] & 0x3F);
    }

    day_ = bcdToDec(timeRaw[4] & 0x3F);
    month_ = bcdToDec(timeRaw[5] & 0x1F);
    year_ = bcdToDec(timeRaw[6]);

    // DS3231 temperature is 10-bit two's complement: MSB signed integer + upper 2 bits of LSB * 0.25
    const int8_t tempInt = static_cast<int8_t>(tempRaw[0]);
    const uint8_t tempFrac = (tempRaw[1] >> 6) & 0x03;
    tempC_ = static_cast<float>(tempInt) + (static_cast<float>(tempFrac) * 0.25f);
    return true;
}
