#include "testers/ssd1306_tester.h"

#include <Arduino.h>
#include <Wire.h>

#include <cstdio>

#include "board_config.h"

namespace {

bool pingOled(uint8_t addr) {
    Wire1.beginTransmission(addr);
    return Wire1.endTransmission(true) == 0;
}

}  // namespace

SSD1306Tester::SSD1306Tester()
    : display_(OLED_WIDTH, OLED_HEIGHT, &Wire1, -1, I2C_CLOCK_HZ, I2C_CLOCK_HZ) {}

const char* SSD1306Tester::name() const {
    return "SSD1306";
}

bool SSD1306Tester::detect(const I2CScanResult& scan, uint8_t& outAddr) const {
    bool foundSecondary = false;

    for (uint8_t i = 0; i < scan.totalCount; ++i) {
        const I2CDeviceInfo& dev = scan.devices[i];
        if (dev.isOnboard || dev.kind != DeviceKind::SSD1306) {
            continue;
        }
        if (dev.address == ADDR_PRIMARY) {
            outAddr = ADDR_PRIMARY;
            return true;
        }
        if (dev.address == ADDR_SECONDARY) {
            foundSecondary = true;
        }
    }

    if (foundSecondary) {
        outAddr = ADDR_SECONDARY;
        return true;
    }
    return false;
}

bool SSD1306Tester::init(uint8_t addr, LogBuffer& log) {
    reset();

    if (!pingOled(addr)) {
        log.add(LogLevel::ERR, "SSD1306 sem ACK @ 0x%02X", addr);
        return false;
    }

    // periphBegin=false preserves I2CBus pin/clock configuration on Wire.
    if (!display_.begin(SSD1306_SWITCHCAPVCC, addr, true, false)) {
        log.add(LogLevel::ERR, "SSD1306 init falhou @ 0x%02X", addr);
        return false;
    }

    addr_ = addr;
    renderScreen();

    if (!pingOled(addr_)) {
        log.add(LogLevel::ERR, "SSD1306 perdeu ACK @ 0x%02X", addr_);
        reset();
        return false;
    }

    ready_ = true;
    lastUpdateMs_ = millis();
    log.add(LogLevel::OK, "SSD1306 OK @ 0x%02X", addr_);
    return true;
}

bool SSD1306Tester::update(uint32_t nowMs, LogBuffer& log) {
    (void)log;
    if (!ready_) {
        return false;
    }

    if (static_cast<int32_t>(nowMs - lastUpdateMs_) < static_cast<int32_t>(UPDATE_INTERVAL_MS)) {
        return true;
    }
    lastUpdateMs_ = nowMs;

    return pingOled(addr_);
}

bool SSD1306Tester::manualTest(LogBuffer& log) {
    if (!ready_) {
        return false;
    }

    ++testCount_;
    inverted_ = !inverted_;
    renderScreen();

    if (!pingOled(addr_)) {
        log.add(LogLevel::ERR, "SSD1306 falha no teste @ 0x%02X", addr_);
        return false;
    }

    lastUpdateMs_ = millis();
    log.add(
        LogLevel::OK,
        "SSD1306 teste #%lu (%s)",
        static_cast<unsigned long>(testCount_),
        inverted_ ? "INV" : "NORM");
    return true;
}

void SSD1306Tester::reset() {
    addr_ = 0;
    ready_ = false;
    inverted_ = false;
    testCount_ = 0;
    lastUpdateMs_ = 0;
}

bool SSD1306Tester::isReady() const {
    return ready_;
}

void SSD1306Tester::formatSummary(char* buf, size_t len) const {
    if (buf == nullptr || len == 0) {
        return;
    }

    if (!ready_) {
        std::snprintf(buf, len, "Aguardando OLED (0x3C/0x3D)");
    } else if (testCount_ == 0) {
        std::snprintf(buf, len, "OLED 128x64 ativo");
    } else {
        std::snprintf(
            buf,
            len,
            "OLED OK | Teste #%lu %s",
            static_cast<unsigned long>(testCount_),
            inverted_ ? "INV" : "NORM");
    }
    buf[len - 1] = '\0';
}

void SSD1306Tester::renderScreen() {
    display_.clearDisplay();
    display_.drawRect(0, 0, OLED_WIDTH, OLED_HEIGHT, SSD1306_WHITE);
    display_.drawRect(2, 2, OLED_WIDTH - 4, OLED_HEIGHT - 4, SSD1306_WHITE);

    display_.setTextColor(SSD1306_WHITE);
    display_.setTextSize(1);
    display_.setCursor(18, 8);
    display_.print("CYD I2C TESTER");

    display_.drawFastHLine(8, 20, OLED_WIDTH - 16, SSD1306_WHITE);

    display_.setTextSize(2);
    display_.setCursor(5, 26);
    display_.print("SSD1306 OK");

    display_.setTextSize(1);
    char footer[24] = {0};
    if (testCount_ == 0) {
        std::snprintf(footer, sizeof(footer), "ADDR: 0x%02X", addr_);
    } else {
        std::snprintf(
            footer,
            sizeof(footer),
            "0x%02X  TESTE #%lu",
            addr_,
            static_cast<unsigned long>(testCount_));
    }
    display_.setCursor(10, 48);
    display_.print(footer);

    display_.invertDisplay(inverted_);
    display_.display();
}
