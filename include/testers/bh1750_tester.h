#pragma once

#include <cstddef>
#include <cstdint>

#include "device_tester.h"

class Bh1750Tester : public DeviceTester {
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
    static constexpr uint8_t ADDR_PRIMARY = 0x23;
    static constexpr uint8_t ADDR_SECONDARY = 0x5C;
    static constexpr uint32_t UPDATE_INTERVAL_MS = 1500;

    bool sendCmd(uint8_t cmd) const;
    bool readLux(float& outLux) const;

    uint8_t addr_ = 0;
    bool ready_ = false;
    bool hasReading_ = false;
    float lux_ = 0.0f;
    uint32_t lastUpdateMs_ = 0;
};
