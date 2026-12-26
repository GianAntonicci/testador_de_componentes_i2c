#pragma once

#include <cstddef>
#include <cstdint>

#include "device_tester.h"

class Aht20Tester : public DeviceTester {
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
    static constexpr uint8_t ADDR_PRIMARY = 0x38;
    static constexpr uint32_t UPDATE_INTERVAL_MS = 2000;
    static constexpr uint32_t MEAS_WAIT_MS = 85;

    bool readStatus(uint8_t& outStatus) const;
    bool ensureCalibrated() const;
    bool triggerMeasurement() const;
    bool readMeasurement(float& outTempC, float& outHum) const;

    uint8_t addr_ = 0;
    bool ready_ = false;
    bool hasReading_ = false;
    bool measPending_ = false;
    float tempC_ = 0.0f;
    float humidity_ = 0.0f;
    uint32_t lastUpdateMs_ = 0;
    uint32_t measStartMs_ = 0;
};
