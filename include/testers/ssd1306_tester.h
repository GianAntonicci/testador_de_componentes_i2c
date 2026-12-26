#pragma once

#include <Adafruit_SSD1306.h>

#include <cstddef>
#include <cstdint>

#include "device_tester.h"

class SSD1306Tester : public DeviceTester {
public:
    static constexpr uint8_t ADDR_PRIMARY = 0x3C;
    static constexpr uint8_t ADDR_SECONDARY = 0x3D;
    static constexpr uint16_t OLED_WIDTH = 128;
    static constexpr uint16_t OLED_HEIGHT = 64;
    static constexpr uint32_t UPDATE_INTERVAL_MS = 2000;

    SSD1306Tester();

    const char* name() const override;
    bool detect(const I2CScanResult& scan, uint8_t& outAddr) const override;
    bool init(uint8_t addr, LogBuffer& log) override;
    bool update(uint32_t nowMs, LogBuffer& log) override;
    bool manualTest(LogBuffer& log) override;
    void reset() override;
    bool isReady() const override;
    void formatSummary(char* buf, size_t len) const override;

private:
    void renderScreen();

    Adafruit_SSD1306 display_;
    uint8_t addr_ = 0;
    bool ready_ = false;
    bool inverted_ = false;
    uint32_t testCount_ = 0;
    uint32_t lastUpdateMs_ = 0;
};
