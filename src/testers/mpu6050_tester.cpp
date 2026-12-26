#include "testers/mpu6050_tester.h"

#include <Arduino.h>
#include <Wire.h>

#include <cstdio>

namespace {

constexpr uint8_t REG_PWR_MGMT_1 = 0x6B;
constexpr uint8_t REG_ACCEL_XOUT_H = 0x3B;
constexpr uint8_t REG_WHO_AM_I = 0x75;
constexpr uint8_t CHIP_ID_MPU6050 = 0x68;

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

int16_t s16Be(const uint8_t* p) {
    return static_cast<int16_t>((static_cast<uint16_t>(p[0]) << 8) | p[1]);
}

bool isMpuKind(DeviceKind kind) {
    return kind == DeviceKind::MPU6050 ||
           kind == DeviceKind::MPU6500 ||
           kind == DeviceKind::MPU9250;
}

}  // namespace

const char* Mpu6050Tester::name() const {
    return "MPU6050";
}

bool Mpu6050Tester::detect(const I2CScanResult& scan, uint8_t& outAddr) const {
    bool foundSecondary = false;

    for (uint8_t i = 0; i < scan.totalCount; ++i) {
        const I2CDeviceInfo& dev = scan.devices[i];
        if (dev.isOnboard || !isMpuKind(dev.kind)) {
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

bool Mpu6050Tester::init(uint8_t addr, LogBuffer& log) {
    reset();
    addr_ = addr;

    uint8_t id = 0;
    if (readRegs(addr_, REG_WHO_AM_I, &id, 1)) {
        whoAmI_ = id;
    }

    // Wake up from sleep mode
    if (!writeReg(addr_, REG_PWR_MGMT_1, 0x00)) {
        log.add(LogLevel::ERR, "MPU6050 wake falhou @ 0x%02X", addr_);
        reset();
        return false;
    }
    delay(10);

    float ax = 0.0f;
    float ay = 0.0f;
    float az = 0.0f;
    float temp = 0.0f;
    if (!readSample(ax, ay, az, temp)) {
        log.add(LogLevel::ERR, "MPU6050 leitura falhou @ 0x%02X", addr_);
        reset();
        return false;
    }

    ax_ = ax;
    ay_ = ay;
    az_ = az;
    tempC_ = temp;
    hasReading_ = true;
    ready_ = true;
    lastUpdateMs_ = millis();

    log.add(LogLevel::OK, "MPU6050 OK @ 0x%02X: %.2f,%.2f,%.2fg", addr_, ax_, ay_, az_);
    return true;
}

bool Mpu6050Tester::update(uint32_t nowMs, LogBuffer& log) {
    (void)log;
    if (!ready_) {
        return false;
    }

    if (static_cast<int32_t>(nowMs - lastUpdateMs_) < static_cast<int32_t>(UPDATE_INTERVAL_MS)) {
        return true;
    }
    lastUpdateMs_ = nowMs;

    float ax = 0.0f;
    float ay = 0.0f;
    float az = 0.0f;
    float temp = 0.0f;
    if (!readSample(ax, ay, az, temp)) {
        return false;
    }

    ax_ = ax;
    ay_ = ay;
    az_ = az;
    tempC_ = temp;
    hasReading_ = true;
    return true;
}

bool Mpu6050Tester::manualTest(LogBuffer& log) {
    if (!ready_) {
        return false;
    }

    float ax = 0.0f;
    float ay = 0.0f;
    float az = 0.0f;
    float temp = 0.0f;
    if (!readSample(ax, ay, az, temp)) {
        log.add(LogLevel::ERR, "MPU6050 falha no teste @ 0x%02X", addr_);
        return false;
    }

    ax_ = ax;
    ay_ = ay;
    az_ = az;
    tempC_ = temp;
    hasReading_ = true;
    lastUpdateMs_ = millis();

    log.add(LogLevel::OK, "MPU: %.2f,%.2f,%.2fg %.1fC", ax_, ay_, az_, tempC_);
    return true;
}

void Mpu6050Tester::reset() {
    addr_ = 0;
    whoAmI_ = 0;
    ready_ = false;
    hasReading_ = false;
    ax_ = 0.0f;
    ay_ = 0.0f;
    az_ = 0.0f;
    tempC_ = 0.0f;
    lastUpdateMs_ = 0;
}

bool Mpu6050Tester::isReady() const {
    return ready_;
}

void Mpu6050Tester::formatSummary(char* buf, size_t len) const {
    if (buf == nullptr || len == 0) {
        return;
    }

    if (!ready_ || !hasReading_) {
        std::snprintf(buf, len, "Aguardando MPU6050/9250");
    } else {
        std::snprintf(buf, len, "A:%.2f,%.2f,%.2fg %.1fC", ax_, ay_, az_, tempC_);
    }
    buf[len - 1] = '\0';
}

bool Mpu6050Tester::readSample(float& ax, float& ay, float& az, float& tempC) {
    uint8_t raw[8] = {0};
    if (!readRegs(addr_, REG_ACCEL_XOUT_H, raw, sizeof(raw))) {
        return false;
    }

    ax = static_cast<float>(s16Be(&raw[0])) / 16384.0f;
    ay = static_cast<float>(s16Be(&raw[2])) / 16384.0f;
    az = static_cast<float>(s16Be(&raw[4])) / 16384.0f;
    const float rawTemp = static_cast<float>(s16Be(&raw[6]));
    if (whoAmI_ == CHIP_ID_MPU6050 || whoAmI_ == 0) {
        tempC = (rawTemp / 340.0f) + 36.53f;
    } else {
        // MPU6500 / MPU9250 temperature formula per datasheet
        tempC = (rawTemp / 333.87f) + 21.0f;
    }
    return true;
}
