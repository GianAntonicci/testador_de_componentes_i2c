#include "i2c_bus.h"

#include <Arduino.h>
#include <Wire.h>

#include <cstdio>
#include <cstring>

#include "board_config.h"

namespace {

constexpr uint8_t I2C_ADDR_MIN = 0x01;
constexpr uint8_t I2C_ADDR_MAX = 0x7F;
constexpr uint8_t I2C_ERR_OK = 0;
constexpr uint8_t I2C_ERR_OTHER = 4;
constexpr uint8_t I2C_ERR_TIMEOUT = 5;
constexpr uint8_t MAX_CONSECUTIVE_BUS_ERRORS = 3;

bool isShortHealth(BusHealth health) {
    return health == BusHealth::SHORT_SDA ||
           health == BusHealth::SHORT_SCL ||
           health == BusHealth::SHORT_BOTH;
}

constexpr uint8_t REG_BMP_BME_CHIP_ID = 0xD0;
constexpr uint8_t CHIP_ID_BMP280 = 0x58;
constexpr uint8_t CHIP_ID_BME280 = 0x60;

constexpr uint8_t REG_MPU_WHO_AM_I = 0x75;
constexpr uint8_t CHIP_ID_MPU6050 = 0x68;
constexpr uint8_t CHIP_ID_MPU6500 = 0x70;
constexpr uint8_t CHIP_ID_MPU9250 = 0x71;

void copyName(char (&dst)[24], const char* src) {
    std::strncpy(dst, src, sizeof(dst) - 1);
    dst[sizeof(dst) - 1] = '\0';
}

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

bool probeSht3xWithStop(uint8_t addr, bool sendStop) {
    Wire.beginTransmission(addr);
    Wire.write(0xF3);
    Wire.write(0x2D);
    if (Wire.endTransmission(sendStop) != I2C_ERR_OK) {
        return false;
    }

    const uint8_t received = Wire.requestFrom(addr, static_cast<uint8_t>(3));
    if (received != 3) {
        while (Wire.available()) {
            Wire.read();
        }
        return false;
    }

    uint8_t buf[3] = {0};
    for (uint8_t i = 0; i < 3; ++i) {
        buf[i] = static_cast<uint8_t>(Wire.read());
    }
    return crc8Sht3x(buf, 2) == buf[2];
}

bool probeSht3x(uint8_t addr) {
    // Prefer STOP+START; fall back to Repeated Start for strict SHT3x-DIS status reads.
    return probeSht3xWithStop(addr, true) || probeSht3xWithStop(addr, false);
}

bool probeIna219(I2CBus& bus, uint8_t addr) {
    uint8_t buf[2] = {0};
    if (!bus.readRegs(addr, 0x00, buf, 2)) {
        return false;
    }
    return !(buf[0] == 0xFF && buf[1] == 0xFF);
}

bool probeDs3231(I2CBus& bus, uint8_t addr) {
    uint8_t buf[3] = {0};
    if (!bus.readRegs(addr, 0x00, buf, 3)) {
        return false;
    }
    const uint8_t secLo = buf[0] & 0x0F;
    const uint8_t secHi = (buf[0] >> 4) & 0x07;
    const uint8_t minLo = buf[1] & 0x0F;
    const uint8_t minHi = (buf[1] >> 4) & 0x07;
    return secLo <= 9 && secHi <= 5 && minLo <= 9 && minHi <= 5;
}

}  // namespace

BusHealth I2CBus::begin() {
    const BusHealth lineHealth = checkLinesInternal();
    initWire();
    lastResult_.health = lineHealth;
    return lineHealth;
}

BusHealth I2CBus::recheckLines() {
    if (wireInitialized_) {
        Wire.end();
        wireInitialized_ = false;
    }

    const BusHealth lineHealth = checkLinesInternal();
    initWire();
    lastResult_.health = lineHealth;
    return lineHealth;
}

const I2CScanResult& I2CBus::scan() {
    lastResult_.scanCount++;
    lastResult_.totalCount = 0;
    lastResult_.externalCount = 0;
    std::memset(lastResult_.devices, 0, sizeof(lastResult_.devices));

    if (!wireInitialized_ || isShortHealth(lastResult_.health)) {
        const BusHealth lineHealth = recheckLines();
        if (lineHealth != BusHealth::OK) {
            lastResult_.health = lineHealth;
            return lastResult_;
        }
    }

    uint8_t scanErrors = 0;
    uint8_t consecutiveBusErrors = 0;

    for (uint8_t addr = I2C_ADDR_MIN; addr <= I2C_ADDR_MAX; ++addr) {
        uint8_t err = 0;
        const bool ack = ping(addr, &err);

        if (ack) {
            consecutiveBusErrors = 0;
            if (lastResult_.totalCount < I2CScanResult::MAX_DEVICES) {
                I2CDeviceInfo& info = lastResult_.devices[lastResult_.totalCount];
                identifyDevice(addr, info);
                lastResult_.totalCount++;
                if (!info.isOnboard) {
                    lastResult_.externalCount++;
                }
            }
        } else if (err == I2C_ERR_OTHER || err == I2C_ERR_TIMEOUT) {
            scanErrors++;
            consecutiveBusErrors++;
            if (consecutiveBusErrors >= MAX_CONSECUTIVE_BUS_ERRORS) {
                break;
            }
        } else {
            consecutiveBusErrors = 0;
        }
    }

    lastResult_.errorCount += scanErrors;

    if (scanErrors > 0) {
        const BusHealth lineHealth = recheckLines();
        if (lineHealth != BusHealth::OK) {
            lastResult_.health = lineHealth;
        } else {
            lastResult_.health = BusHealth::BUS_ERROR;
        }
    } else if (lastResult_.externalCount == 0) {
        lastResult_.health = BusHealth::NO_DEVICES;
    } else {
        lastResult_.health = BusHealth::OK;
    }

    return lastResult_;
}

bool I2CBus::readRegs(uint8_t addr, uint8_t reg, uint8_t* buf, size_t len) {
    if (!wireInitialized_ || buf == nullptr || len == 0 || len > 32) {
        return false;
    }

    // Use STOP+START instead of repeated start to avoid glitches on shared ESP32-S3 bus.
    Wire.beginTransmission(addr);
    Wire.write(reg);
    if (Wire.endTransmission(true) != I2C_ERR_OK) {
        return false;
    }

    const uint8_t received = Wire.requestFrom(addr, static_cast<uint8_t>(len));
    if (received != len) {
        while (Wire.available()) {
            Wire.read();
        }
        return false;
    }

    for (size_t i = 0; i < len; ++i) {
        if (!Wire.available()) {
            return false;
        }
        buf[i] = static_cast<uint8_t>(Wire.read());
    }
    return true;
}

bool I2CBus::readReg(uint8_t addr, uint8_t reg, uint8_t& outVal) {
    return readRegs(addr, reg, &outVal, 1);
}

bool I2CBus::ping(uint8_t addr, uint8_t* outErr) {
    if (!wireInitialized_) {
        if (outErr != nullptr) {
            *outErr = I2C_ERR_OTHER;
        }
        return false;
    }

    Wire.beginTransmission(addr);
    const uint8_t err = Wire.endTransmission(true);
    if (outErr != nullptr) {
        *outErr = err;
    }
    return err == I2C_ERR_OK;
}

const I2CScanResult& I2CBus::lastResult() const {
    return lastResult_;
}

const I2CDeviceInfo* I2CBus::findExternal(uint8_t addr) const {
    for (uint8_t i = 0; i < lastResult_.totalCount; ++i) {
        const I2CDeviceInfo& dev = lastResult_.devices[i];
        if (!dev.isOnboard && dev.address == addr) {
            return &dev;
        }
    }
    return nullptr;
}

bool I2CBus::isOnboardAddr(uint8_t addr) {
    for (const uint8_t onboardAddr : ONBOARD_I2C_ADDRS) {
        if (addr == onboardAddr) {
            return true;
        }
    }
    return false;
}

const char* I2CBus::healthToString(BusHealth h) {
    switch (h) {
        case BusHealth::OK:
            return "OK";
        case BusHealth::NO_DEVICES:
            return "NO_DEVICES";
        case BusHealth::SHORT_SDA:
            return "SHORT_SDA";
        case BusHealth::SHORT_SCL:
            return "SHORT_SCL";
        case BusHealth::SHORT_BOTH:
            return "SHORT_BOTH";
        case BusHealth::BUS_ERROR:
            return "BUS_ERROR";
    }
    return "UNKNOWN";
}

BusHealth I2CBus::checkLinesInternal() {
    pinMode(PIN_I2C_SDA, INPUT_PULLUP);
    pinMode(PIN_I2C_SCL, INPUT_PULLUP);
    delayMicroseconds(50);

    const bool sdaHigh = (digitalRead(PIN_I2C_SDA) == HIGH);
    const bool sclHigh = (digitalRead(PIN_I2C_SCL) == HIGH);

    lastResult_.sdaHigh = sdaHigh;
    lastResult_.sclHigh = sclHigh;

    if (!sdaHigh && !sclHigh) {
        return BusHealth::SHORT_BOTH;
    }
    if (!sdaHigh) {
        return BusHealth::SHORT_SDA;
    }
    if (!sclHigh) {
        return BusHealth::SHORT_SCL;
    }
    return BusHealth::OK;
}

void I2CBus::initWire() {
    Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
    Wire.setClock(I2C_CLOCK_HZ);
    Wire.setTimeOut(I2C_TIMEOUT_MS);
    wireInitialized_ = true;
}

void I2CBus::identifyDevice(uint8_t addr, I2CDeviceInfo& info) {
    info.address = addr;
    info.chipId = 0;
    info.hasChipId = false;
    info.isOnboard = isOnboardAddr(addr);
    info.kind = info.isOnboard ? DeviceKind::ONBOARD : DeviceKind::UNKNOWN;

    uint8_t id = 0;

    switch (addr) {
        case 0x18:
            copyName(info.name, "ES8311 Audio [INT]");
            return;

        case 0x38:
            copyName(info.name, "FT6336 Touch [INT]");
            return;

        case 0x23:
        case 0x5C:
            info.kind = DeviceKind::BH1750;
            copyName(info.name, "BH1750 Lux");
            return;

        case 0x27:
        case 0x3F:
            info.kind = DeviceKind::PCF8574_LCD;
            copyName(info.name, "PCF8574/LCD");
            return;

        case 0x3C:
        case 0x3D:
            info.kind = DeviceKind::SSD1306;
            copyName(info.name, "SSD1306");
            return;

        case 0x40:
        case 0x41:
            if (probeIna219(*this, addr)) {
                info.kind = DeviceKind::INA219;
                copyName(info.name, "INA219");
            } else {
                std::snprintf(info.name, sizeof(info.name), "Unknown 0x%02X", addr);
            }
            return;

        case 0x44:
        case 0x45:
            if (probeSht3x(addr)) {
                info.kind = DeviceKind::SHT3X;
                copyName(info.name, "SHT3x");
            } else if (probeIna219(*this, addr)) {
                info.kind = DeviceKind::INA219;
                copyName(info.name, "INA219");
            } else {
                std::snprintf(info.name, sizeof(info.name), "Unknown 0x%02X", addr);
            }
            return;

        case 0x48:
        case 0x49:
        case 0x4A:
        case 0x4B:
            info.kind = DeviceKind::ADS1115;
            copyName(info.name, "ADS1115");
            return;

        case 0x50:
        case 0x51:
        case 0x52:
        case 0x53:
        case 0x54:
        case 0x55:
        case 0x56:
        case 0x57:
            info.kind = DeviceKind::EEPROM_24C;
            copyName(info.name, "AT24Cxx EEPROM");
            return;

        case 0x68:
        case 0x69:
            if (readReg(addr, REG_MPU_WHO_AM_I, id)) {
                if (id == CHIP_ID_MPU6050) {
                    info.hasChipId = true;
                    info.chipId = id;
                    info.kind = DeviceKind::MPU6050;
                    copyName(info.name, "MPU6050");
                    return;
                }
                if (id == CHIP_ID_MPU6500) {
                    info.hasChipId = true;
                    info.chipId = id;
                    info.kind = DeviceKind::MPU6500;
                    copyName(info.name, "MPU6500");
                    return;
                }
                if (id == CHIP_ID_MPU9250) {
                    info.hasChipId = true;
                    info.chipId = id;
                    info.kind = DeviceKind::MPU9250;
                    copyName(info.name, "MPU9250");
                    return;
                }
            }
            if (addr == 0x68 && probeDs3231(*this, addr)) {
                info.kind = DeviceKind::DS3231;
                copyName(info.name, "DS3231 RTC");
            } else {
                std::snprintf(info.name, sizeof(info.name), "Unknown 0x%02X", addr);
            }
            return;

        case 0x76:
        case 0x77:
            if (readReg(addr, REG_BMP_BME_CHIP_ID, id)) {
                info.hasChipId = true;
                info.chipId = id;
                if (id == CHIP_ID_BME280) {
                    info.kind = DeviceKind::BME280;
                    copyName(info.name, "BME280");
                } else if (id == CHIP_ID_BMP280) {
                    info.kind = DeviceKind::BMP280;
                    copyName(info.name, "BMP280");
                } else {
                    copyName(info.name, "BMP/BME280?");
                }
            } else {
                copyName(info.name, "BMP280/BME280");
            }
            return;

        default:
            std::snprintf(info.name, sizeof(info.name), "Unknown 0x%02X", addr);
            return;
    }
}
