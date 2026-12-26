#pragma once

#include <cstddef>
#include <cstdint>

#include "device_tester.h"

class Mpu6050Tester : public DeviceTester {
public:
    const char* name() const override;
    bool detect(const I2CScanResult& scan, uint8_t& outAddr) const override;
    bool init(uint8_t addr, LogBuffer& log) override;
    bool update(uint32_t nowMs, LogBuffer& log) override;
    bool manualTest(LogBuffer& log) override;
    void reset() override;
    bool isReady() const override;
    void formatSummary(char* buf, size_t len) const override;

private:
    static constexpr uint8_t ADDR_PRIMARY = 0x68;
    static constexpr uint8_t ADDR_SECONDARY = 0x69;
    static constexpr uint32_t UPDATE_INTERVAL_MS = 1000;

    bool readSample(float& ax, float& ay, float& az, float& tempC);

    uint8_t addr_ = 0;
    uint8_t whoAmI_ = 0;
    bool ready_ = false;
    bool hasReading_ = false;
    float ax_ = 0.0f;
    float ay_ = 0.0f;
    float az_ = 0.0f;
    float tempC_ = 0.0f;
    uint32_t lastUpdateMs_ = 0;
};
