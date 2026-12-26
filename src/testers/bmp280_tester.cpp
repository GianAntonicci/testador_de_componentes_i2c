#include "testers/bmp280_tester.h"

#include <Arduino.h>
#include <Wire.h>

#include <cmath>
#include <cstdio>

namespace {

constexpr uint8_t REG_CALIB_START = 0x88;
constexpr uint8_t REG_CHIP_ID = 0xD0;
constexpr uint8_t REG_CTRL_MEAS = 0xF4;
constexpr uint8_t REG_CONFIG = 0xF5;
constexpr uint8_t REG_PRESS_MSB = 0xF7;
constexpr uint8_t CHIP_ID_BMP280 = 0x58;

constexpr float TEMP_LOG_DELTA_C = 0.5f;
constexpr float PRESS_LOG_DELTA_HPA = 1.0f;

bool writeReg(uint8_t addr, uint8_t reg, uint8_t val) {
    Wire1.beginTransmission(addr);
    Wire1.write(reg);
    Wire1.write(val);
    return Wire1.endTransmission(true) == 0;
}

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

uint16_t u16Le(const uint8_t* p) {
    return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

int16_t s16Le(const uint8_t* p) {
    return static_cast<int16_t>(u16Le(p));
}

}  // namespace

const char* BMP280Tester::name() const {
    return "BMP280";
}

bool BMP280Tester::detect(const I2CScanResult& scan, uint8_t& outAddr) const {
    bool foundSecondary = false;

    for (uint8_t i = 0; i < scan.totalCount; ++i) {
        const I2CDeviceInfo& dev = scan.devices[i];
        if (dev.isOnboard || dev.kind != DeviceKind::BMP280) {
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

bool BMP280Tester::init(uint8_t addr, LogBuffer& log) {
    reset();
    addr_ = addr;

    uint8_t chipId = 0;
    if (!readRegs(addr_, REG_CHIP_ID, &chipId, 1) || chipId != CHIP_ID_BMP280) {
        log.add(LogLevel::ERR, "BMP280 ID invalido @ 0x%02X", addr_);
        reset();
        return false;
    }

    if (!readCalibration()) {
        log.add(LogLevel::ERR, "BMP280 calib falhou @ 0x%02X", addr_);
        reset();
        return false;
    }

    // Normal mode, temp 1x, press 1x, standby 1000ms, filter off
    if (!writeReg(addr_, REG_CONFIG, 0xA0) || !writeReg(addr_, REG_CTRL_MEAS, 0x27)) {
        log.add(LogLevel::ERR, "BMP280 config falhou @ 0x%02X", addr_);
        reset();
        return false;
    }

    delay(12);

    float temp = 0.0f;
    float press = 0.0f;
    if (!readSample(temp, press)) {
        log.add(LogLevel::ERR, "BMP280 leitura inicial falhou @ 0x%02X", addr_);
        reset();
        return false;
    }

    tempC_ = temp;
    pressureHpa_ = press;
    lastLoggedTempC_ = temp;
    lastLoggedPressureHpa_ = press;
    hasReading_ = true;
    ready_ = true;
    lastUpdateMs_ = millis();

    log.add(LogLevel::OK, "BMP280 OK @ 0x%02X: %.1fC %.1fhPa", addr_, tempC_, pressureHpa_);
    return true;
}

bool BMP280Tester::update(uint32_t nowMs, LogBuffer& log) {
    if (!ready_) {
        return false;
    }

    if (static_cast<int32_t>(nowMs - lastUpdateMs_) < static_cast<int32_t>(UPDATE_INTERVAL_MS)) {
        return true;
    }
    lastUpdateMs_ = nowMs;

    float temp = 0.0f;
    float press = 0.0f;
    if (!readSample(temp, press)) {
        return false;
    }

    tempC_ = temp;
    pressureHpa_ = press;
    hasReading_ = true;

    if (std::fabs(tempC_ - lastLoggedTempC_) >= TEMP_LOG_DELTA_C ||
        std::fabs(pressureHpa_ - lastLoggedPressureHpa_) >= PRESS_LOG_DELTA_HPA) {
        lastLoggedTempC_ = tempC_;
        lastLoggedPressureHpa_ = pressureHpa_;
        log.add(LogLevel::INFO, "BMP280: %.1fC %.1fhPa", tempC_, pressureHpa_);
    }

    return true;
}

bool BMP280Tester::manualTest(LogBuffer& log) {
    if (!ready_) {
        return false;
    }

    float temp = 0.0f;
    float press = 0.0f;
    if (!readSample(temp, press)) {
        log.add(LogLevel::ERR, "BMP280 falha no teste @ 0x%02X", addr_);
        return false;
    }

    tempC_ = temp;
    pressureHpa_ = press;
    lastLoggedTempC_ = temp;
    lastLoggedPressureHpa_ = press;
    hasReading_ = true;
    lastUpdateMs_ = millis();

    log.add(LogLevel::OK, "BMP280: %.1fC %.1fhPa", tempC_, pressureHpa_);
    return true;
}

void BMP280Tester::reset() {
    calib_ = CalibData{};
    addr_ = 0;
    ready_ = false;
    hasReading_ = false;
    tempC_ = 0.0f;
    pressureHpa_ = 0.0f;
    lastLoggedTempC_ = 0.0f;
    lastLoggedPressureHpa_ = 0.0f;
    lastUpdateMs_ = 0;
}

bool BMP280Tester::isReady() const {
    return ready_;
}

void BMP280Tester::formatSummary(char* buf, size_t len) const {
    if (buf == nullptr || len == 0) {
        return;
    }

    if (!ready_) {
        std::snprintf(buf, len, "Aguardando BMP280 (ID 0x58)");
    } else if (!hasReading_) {
        std::snprintf(buf, len, "BMP280 pronto (sem leitura)");
    } else {
        std::snprintf(buf, len, "Temp: %.1fC  Pres: %.1fhPa", tempC_, pressureHpa_);
    }
    buf[len - 1] = '\0';
}

bool BMP280Tester::readCalibration() {
    uint8_t raw[24] = {0};
    if (!readRegs(addr_, REG_CALIB_START, raw, sizeof(raw))) {
        return false;
    }

    calib_.digT1 = u16Le(&raw[0]);
    calib_.digT2 = s16Le(&raw[2]);
    calib_.digT3 = s16Le(&raw[4]);
    calib_.digP1 = u16Le(&raw[6]);
    calib_.digP2 = s16Le(&raw[8]);
    calib_.digP3 = s16Le(&raw[10]);
    calib_.digP4 = s16Le(&raw[12]);
    calib_.digP5 = s16Le(&raw[14]);
    calib_.digP6 = s16Le(&raw[16]);
    calib_.digP7 = s16Le(&raw[18]);
    calib_.digP8 = s16Le(&raw[20]);
    calib_.digP9 = s16Le(&raw[22]);

    return calib_.digT1 != 0 && calib_.digP1 != 0;
}

bool BMP280Tester::readSample(float& outTempC, float& outPressureHpa) {
    uint8_t raw[6] = {0};
    if (!readRegs(addr_, REG_PRESS_MSB, raw, sizeof(raw))) {
        return false;
    }

    const int32_t adcP = (static_cast<int32_t>(raw[0]) << 12) |
                         (static_cast<int32_t>(raw[1]) << 4) |
                         (static_cast<int32_t>(raw[2]) >> 4);
    const int32_t adcT = (static_cast<int32_t>(raw[3]) << 12) |
                         (static_cast<int32_t>(raw[4]) << 4) |
                         (static_cast<int32_t>(raw[5]) >> 4);

    if (adcT == 0x80000 || adcP == 0x80000) {
        return false;
    }

    // Bosch BMP280 datasheet floating-point compensation
    double var1 = (static_cast<double>(adcT) / 16384.0 - static_cast<double>(calib_.digT1) / 1024.0) *
                  static_cast<double>(calib_.digT2);
    double var2 = ((static_cast<double>(adcT) / 131072.0 - static_cast<double>(calib_.digT1) / 8192.0) *
                   (static_cast<double>(adcT) / 131072.0 - static_cast<double>(calib_.digT1) / 8192.0)) *
                  static_cast<double>(calib_.digT3);
    const double tFine = var1 + var2;
    const double tempC = tFine / 5120.0;

    var1 = (tFine / 2.0) - 64000.0;
    var2 = var1 * var1 * static_cast<double>(calib_.digP6) / 32768.0;
    var2 = var2 + var1 * static_cast<double>(calib_.digP5) * 2.0;
    var2 = (var2 / 4.0) + (static_cast<double>(calib_.digP4) * 65536.0);
    var1 = (static_cast<double>(calib_.digP3) * var1 * var1 / 524288.0 +
            static_cast<double>(calib_.digP2) * var1) / 524288.0;
    var1 = (1.0 + var1 / 32768.0) * static_cast<double>(calib_.digP1);

    if (var1 == 0.0) {
        return false;
    }

    double p = 1048576.0 - static_cast<double>(adcP);
    p = (p - (var2 / 4096.0)) * 6250.0 / var1;
    var1 = static_cast<double>(calib_.digP9) * p * p / 2147483648.0;
    var2 = p * static_cast<double>(calib_.digP8) / 32768.0;
    p = p + (var1 + var2 + static_cast<double>(calib_.digP7)) / 16.0;

    outTempC = static_cast<float>(tempC);
    outPressureHpa = static_cast<float>(p / 100.0);
    return !std::isnan(outTempC) && !std::isnan(outPressureHpa);
}
