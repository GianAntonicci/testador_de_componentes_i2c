#include "testers/lcd_pcf8574_tester.h"

#include <Arduino.h>
#include <Wire.h>

#include <cstdio>

namespace {

constexpr uint8_t BIT_RS = 0x01;
constexpr uint8_t BIT_EN = 0x04;
constexpr uint8_t BIT_BL = 0x08;

bool pingLcd(uint8_t addr) {
    Wire1.beginTransmission(addr);
    return Wire1.endTransmission(true) == 0;
}

}  // namespace

const char* LcdPcf8574Tester::name() const {
    return "LCD I2C";
}

bool LcdPcf8574Tester::detect(const I2CScanResult& scan, uint8_t& outAddr) const {
    bool foundSecondary = false;

    for (uint8_t i = 0; i < scan.totalCount; ++i) {
        const I2CDeviceInfo& dev = scan.devices[i];
        if (dev.isOnboard || dev.kind != DeviceKind::PCF8574_LCD) {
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

bool LcdPcf8574Tester::init(uint8_t addr, LogBuffer& log) {
    reset();
    addr_ = addr;
    backlightOn_ = true;

    if (!pingLcd(addr_)) {
        log.add(LogLevel::ERR, "LCD sem ACK @ 0x%02X", addr_);
        reset();
        return false;
    }

    // Standard HD44780 4-bit initialization over PCF8574 backpack
    if (!writeExpander(BIT_BL)) {
        log.add(LogLevel::ERR, "LCD falha write @ 0x%02X", addr_);
        reset();
        return false;
    }
    delay(20);

    bool ok = write4Bits(0x30);
    delay(5);
    ok = ok && write4Bits(0x30);
    delay(1);
    ok = ok && write4Bits(0x30);
    delayMicroseconds(200);
    ok = ok && write4Bits(0x20);  // 4-bit mode

    ok = ok && sendCommand(0x28);  // 2 lines, 5x8 font
    ok = ok && sendCommand(0x0C);  // Display ON, cursor OFF
    ok = ok && sendCommand(0x06);  // Entry mode increment
    ok = ok && sendCommand(0x01);  // Clear display
    delay(2);

    ok = ok && renderScreen();

    if (!ok) {
        log.add(LogLevel::ERR, "LCD init falhou @ 0x%02X", addr_);
        reset();
        return false;
    }

    ready_ = true;
    lastUpdateMs_ = millis();
    log.add(LogLevel::OK, "LCD I2C OK @ 0x%02X", addr_);
    return true;
}

bool LcdPcf8574Tester::update(uint32_t nowMs, LogBuffer& log) {
    (void)log;
    if (!ready_) {
        return false;
    }

    if (static_cast<int32_t>(nowMs - lastUpdateMs_) < static_cast<int32_t>(UPDATE_INTERVAL_MS)) {
        return true;
    }
    lastUpdateMs_ = nowMs;

    return pingLcd(addr_);
}

bool LcdPcf8574Tester::manualTest(LogBuffer& log) {
    if (!ready_) {
        return false;
    }

    ++testCount_;
    backlightOn_ = !backlightOn_;

    if (!renderScreen()) {
        log.add(LogLevel::ERR, "LCD falha no teste @ 0x%02X", addr_);
        return false;
    }

    lastUpdateMs_ = millis();
    log.add(
        LogLevel::OK,
        "LCD teste #%lu (BL:%s)",
        static_cast<unsigned long>(testCount_),
        backlightOn_ ? "ON" : "OFF");
    return true;
}

void LcdPcf8574Tester::reset() {
    addr_ = 0;
    ready_ = false;
    backlightOn_ = true;
    testCount_ = 0;
    lastUpdateMs_ = 0;
}

bool LcdPcf8574Tester::isReady() const {
    return ready_;
}

void LcdPcf8574Tester::formatSummary(char* buf, size_t len) const {
    if (buf == nullptr || len == 0) {
        return;
    }

    if (!ready_) {
        std::snprintf(buf, len, "Aguardando LCD (0x27/0x3F)");
    } else if (testCount_ == 0) {
        std::snprintf(buf, len, "LCD 16x2/20x4 ativo (BL:ON)");
    } else {
        std::snprintf(
            buf,
            len,
            "LCD OK | #%lu BL:%s",
            static_cast<unsigned long>(testCount_),
            backlightOn_ ? "ON" : "OFF");
    }
    buf[len - 1] = '\0';
}

bool LcdPcf8574Tester::writeExpander(uint8_t data) const {
    const uint8_t payload = backlightOn_ ? (data | BIT_BL) : (data & ~BIT_BL);
    Wire1.beginTransmission(addr_);
    Wire1.write(payload);
    return Wire1.endTransmission(true) == 0;
}

bool LcdPcf8574Tester::pulseEnable(uint8_t data) const {
    if (!writeExpander(data | BIT_EN)) {
        return false;
    }
    delayMicroseconds(2);
    if (!writeExpander(data & ~BIT_EN)) {
        return false;
    }
    delayMicroseconds(50);
    return true;
}

bool LcdPcf8574Tester::write4Bits(uint8_t nibbleWithCtrl) const {
    if (!writeExpander(nibbleWithCtrl)) {
        return false;
    }
    return pulseEnable(nibbleWithCtrl);
}

bool LcdPcf8574Tester::sendByte(uint8_t value, bool isData) const {
    const uint8_t ctrl = isData ? BIT_RS : 0x00;
    const uint8_t highNibble = (value & 0xF0) | ctrl;
    const uint8_t lowNibble = static_cast<uint8_t>((value << 4) & 0xF0) | ctrl;
    return write4Bits(highNibble) && write4Bits(lowNibble);
}

bool LcdPcf8574Tester::sendCommand(uint8_t cmd) const {
    return sendByte(cmd, false);
}

bool LcdPcf8574Tester::writeText(const char* text) const {
    for (size_t i = 0; i < 16; ++i) {
        const char ch = (*text != '\0') ? *text++ : ' ';
        if (!sendByte(static_cast<uint8_t>(ch), true)) {
            return false;
        }
    }
    return true;
}

bool LcdPcf8574Tester::renderScreen() const {
    char line2[28] = {0};
    if (testCount_ == 0) {
        std::snprintf(line2, sizeof(line2), "LCD OK 0x%02X", addr_);
    } else {
        std::snprintf(
            line2,
            sizeof(line2),
            "0x%02X TESTE #%lu",
            addr_,
            static_cast<unsigned long>(testCount_));
    }

    return sendCommand(0x80) && writeText("CYD I2C TESTER") &&
           sendCommand(0xC0) && writeText(line2);
}
