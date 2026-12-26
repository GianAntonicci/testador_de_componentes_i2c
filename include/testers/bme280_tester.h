#pragma once

#include <Adafruit_BME280.h>

#include <cstddef>
#include <cstdint>

#include "device_tester.h"

class BME280Tester : public DeviceTester {
public:
    static constexpr uint8_t ADDR_PRIMARY = 0x76;
    static constexpr uint8_t ADDR_SECONDARY = 0x77;
    static constexpr uint8_t CHIP_ID_BME280 = 0x60;
    static constexpr uint32_t UPDATE_INTERVAL_MS = 2000;

    const char* name() const override;
    bool detect(const I2CScanResult& scan, uint8_t& outAddr) const override;
    bool init(uint8_t addr, LogBuffer& log) override;
    bool update(uint32_t nowMs, LogBuffer& log) override;
    bool manualTest(LogBuffer& log) override;
    void reset() override;
    bool isReady() const override;
    void formatSummary(char* buf, size_t len) const override;

private:
    bool readSample(float& outTempC, float& outHumidity);

    Adafruit_BME280 bme_;
    uint8_t addr_ = 0;
    bool ready_ = false;
    bool hasReading_ = false;
    float tempC_ = 0.0f;
    float humidity_ = 0.0f;
    float lastLoggedTempC_ = 0.0f;
    float lastLoggedHumidity_ = 0.0f;
    uint32_t lastUpdateMs_ = 0;
};
