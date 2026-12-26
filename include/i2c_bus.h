#pragma once

#include <cstddef>
#include <cstdint>

enum class BusHealth : uint8_t {
    OK,
    NO_DEVICES,
    SHORT_SDA,
    SHORT_SCL,
    SHORT_BOTH,
    BUS_ERROR,
};

enum class DeviceKind : uint8_t {
    UNKNOWN,
    ONBOARD,
    SSD1306,
    BMP280,
    BME280,
    PCF8574_LCD,
    MPU6050,
    MPU6500,
    MPU9250,
    DS3231,
    ADS1115,
    BH1750,
    INA219,
    SHT3X,
    AHT20,
    EEPROM_24C,
};

struct I2CDeviceInfo {
    uint8_t address = 0;
    uint8_t chipId = 0;
    bool hasChipId = false;
    bool isOnboard = false;
    DeviceKind kind = DeviceKind::UNKNOWN;
    char name[24] = {0};
};

struct I2CScanResult {
    static constexpr uint8_t MAX_DEVICES = 16;

    BusHealth health = BusHealth::NO_DEVICES;
    bool sdaHigh = true;
    bool sclHigh = true;
    uint8_t totalCount = 0;
    uint8_t externalCount = 0;
    uint32_t errorCount = 0;
    uint32_t scanCount = 0;
    I2CDeviceInfo devices[MAX_DEVICES] = {};
};

class I2CBus {
public:
    BusHealth begin();
    BusHealth recheckLines();
    const I2CScanResult& scan();

    bool readReg(uint8_t addr, uint8_t reg, uint8_t& outVal);
    bool readRegs(uint8_t addr, uint8_t reg, uint8_t* buf, size_t len);
    bool ping(uint8_t addr, uint8_t* outErr = nullptr);

    const I2CScanResult& lastResult() const;
    const I2CDeviceInfo* findExternal(uint8_t addr) const;

    static bool isOnboardAddr(uint8_t addr);
    static const char* healthToString(BusHealth h);

private:
    BusHealth checkLinesInternal();
    void initWire();
    void identifyDevice(uint8_t addr, I2CDeviceInfo& info);

    I2CScanResult lastResult_{};
    bool wireInitialized_ = false;
};
