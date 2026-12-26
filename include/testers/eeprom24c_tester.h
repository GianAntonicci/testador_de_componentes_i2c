#pragma once

#include <cstddef>
#include <cstdint>

#include "device_tester.h"

class Eeprom24cTester : public DeviceTester {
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
    static constexpr uint32_t UPDATE_INTERVAL_MS = 2000;

    bool readSequential4(uint8_t (&outBytes)[4]) const;

    uint8_t addr_ = 0;
    bool ready_ = false;
    bool hasReading_ = false;
    uint8_t preview_[4] = {0, 0, 0, 0};
    uint32_t lastUpdateMs_ = 0;
};
