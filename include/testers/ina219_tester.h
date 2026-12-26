#pragma once

#include <cstddef>
#include <cstdint>

#include "device_tester.h"

class Ina219Tester : public DeviceTester {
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
    static constexpr uint32_t UPDATE_INTERVAL_MS = 1500;

    bool writeReg16(uint8_t reg, uint16_t val) const;
    bool readReg16(uint8_t reg, uint16_t& outVal) const;
    bool readSample(float& outBusV, float& outCurrentMa) const;

    uint8_t addr_ = 0;
    bool ready_ = false;
    bool hasReading_ = false;
    float busVolts_ = 0.0f;
    float currentMa_ = 0.0f;
    uint32_t lastUpdateMs_ = 0;
};
