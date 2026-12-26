#pragma once

#include <cstddef>
#include <cstdint>

#include "device_tester.h"

class LcdPcf8574Tester : public DeviceTester {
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
    static constexpr uint8_t ADDR_PRIMARY = 0x27;
    static constexpr uint8_t ADDR_SECONDARY = 0x3F;
    static constexpr uint32_t UPDATE_INTERVAL_MS = 2000;

    bool writeExpander(uint8_t data) const;
    bool pulseEnable(uint8_t data) const;
    bool write4Bits(uint8_t nibbleWithCtrl) const;
    bool sendByte(uint8_t value, bool isData) const;
    bool sendCommand(uint8_t cmd) const;
    bool writeText(const char* text) const;
    bool renderScreen() const;

    uint8_t addr_ = 0;
    bool ready_ = false;
    bool backlightOn_ = true;
    uint32_t testCount_ = 0;
    uint32_t lastUpdateMs_ = 0;
};
