#pragma once

#include <cstddef>
#include <cstdint>

#include "device_tester.h"

class Ads1115Tester : public DeviceTester {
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
    static constexpr uint32_t CONV_WAIT_MS = 15;

    bool startConversion(uint8_t channel) const;
    bool readConversion(float& outVolts) const;
    bool readChannelBlocking(uint8_t channel, float& outVolts) const;

    uint8_t addr_ = 0;
    bool ready_ = false;
    bool hasReading_ = false;
    bool convPending_ = false;
    uint8_t nextChannel_ = 0;
    float volts_[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    uint32_t lastUpdateMs_ = 0;
    uint32_t convStartMs_ = 0;
};
