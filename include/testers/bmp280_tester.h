#pragma once

#include <cstddef>
#include <cstdint>

#include "device_tester.h"

class BMP280Tester : public DeviceTester {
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
    struct CalibData {
        uint16_t digT1 = 0;
        int16_t digT2 = 0;
        int16_t digT3 = 0;
        uint16_t digP1 = 0;
        int16_t digP2 = 0;
        int16_t digP3 = 0;
        int16_t digP4 = 0;
        int16_t digP5 = 0;
        int16_t digP6 = 0;
        int16_t digP7 = 0;
        int16_t digP8 = 0;
        int16_t digP9 = 0;
    };

    static constexpr uint8_t ADDR_PRIMARY = 0x76;
    static constexpr uint8_t ADDR_SECONDARY = 0x77;
    static constexpr uint32_t UPDATE_INTERVAL_MS = 1500;

    bool readCalibration();
    bool readSample(float& outTempC, float& outPressureHpa);

    CalibData calib_{};
    uint8_t addr_ = 0;
    bool ready_ = false;
    bool hasReading_ = false;
    float tempC_ = 0.0f;
    float pressureHpa_ = 0.0f;
    float lastLoggedTempC_ = 0.0f;
    float lastLoggedPressureHpa_ = 0.0f;
    uint32_t lastUpdateMs_ = 0;
};
