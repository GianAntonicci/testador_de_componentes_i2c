#include <Arduino.h>

#include "board_config.h"
#include "i2c_bus.h"
#include "log_buffer.h"
#include "test_manager.h"
#include "testers/ads1115_tester.h"
#include "testers/bh1750_tester.h"
#include "testers/bme280_tester.h"
#include "testers/bmp280_tester.h"
#include "testers/ds3231_tester.h"
#include "testers/eeprom24c_tester.h"
#include "testers/ina219_tester.h"
#include "testers/lcd_pcf8574_tester.h"
#include "testers/mpu6050_tester.h"
#include "testers/sht3x_tester.h"
#include "testers/ssd1306_tester.h"
#include "touch_ft6336.h"
#include "ui_manager.h"

namespace {

constexpr uint32_t SERIAL_BAUD = 115200;
constexpr uint32_t SCAN_INTERVAL_MS = 2000;
constexpr uint32_t TOUCH_RECOVERY_INTERVAL_MS = 5000;

I2CBus i2cBus;
LogBuffer logBuffer;
TestManager testManager;
TouchFT6336 touch;
UiManager uiManager;
SSD1306Tester ssd1306Tester;
BME280Tester bme280Tester;
BMP280Tester bmp280Tester;
LcdPcf8574Tester lcdPcf8574Tester;
Mpu6050Tester mpu6050Tester;
Ds3231Tester ds3231Tester;
Ads1115Tester ads1115Tester;
Bh1750Tester bh1750Tester;
Ina219Tester ina219Tester;
Sht3xTester sht3xTester;
Eeprom24cTester eeprom24cTester;

uint32_t lastScanMs = 0;
uint32_t lastTouchRecoveryMs = 0;
bool hasAttemptedTouchRecovery = false;
BusHealth prevHealth = BusHealth::NO_DEVICES;
uint8_t prevExternalCount = 0xFF;

bool isBusShorted(BusHealth health) {
    return health == BusHealth::SHORT_SDA ||
           health == BusHealth::SHORT_SCL ||
           health == BusHealth::SHORT_BOTH;
}

bool hasDeviceAt(const I2CScanResult& scan, uint8_t addr) {
    for (uint8_t i = 0; i < scan.totalCount; ++i) {
        if (scan.devices[i].address == addr) {
            return true;
        }
    }
    return false;
}

void tryRecoverTouch(uint32_t nowMs, const I2CScanResult& scan) {
    if (touch.isAvailable()) {
        hasAttemptedTouchRecovery = false;
        return;
    }
    if (touch.hasAddressConflict() || isBusShorted(scan.health)) {
        return;
    }
    if (hasAttemptedTouchRecovery &&
        static_cast<int32_t>(nowMs - lastTouchRecoveryMs) < static_cast<int32_t>(TOUCH_RECOVERY_INTERVAL_MS)) {
        return;
    }
    hasAttemptedTouchRecovery = true;
    lastTouchRecoveryMs = nowMs;
    if (touch.begin()) {
        logBuffer.add(LogLevel::OK, "Touch FT6336 recuperado (0x%02X)", TOUCH_I2C_ADDR);
    } else if (touch.hasAddressConflict()) {
        logBuffer.add(LogLevel::ERR, "Conflito 0x%02X: modulo externo trava touch", TOUCH_I2C_ADDR);
    } else if (hasDeviceAt(scan, TOUCH_I2C_ADDR)) {
        logBuffer.add(LogLevel::WARN, "Touch FT6336 falhou na recuperacao");
    }
}

LogLevel healthToLogLevel(BusHealth health) {
    switch (health) {
        case BusHealth::OK:
            return LogLevel::OK;
        case BusHealth::NO_DEVICES:
            return LogLevel::WARN;
        case BusHealth::SHORT_SDA:
        case BusHealth::SHORT_SCL:
        case BusHealth::SHORT_BOTH:
        case BusHealth::BUS_ERROR:
            return LogLevel::ERR;
    }
    return LogLevel::INFO;
}

void logScanSummary(const I2CScanResult& res, bool forceLog) {
    const bool stateChanged =
        forceLog || (res.health != prevHealth) || (res.externalCount != prevExternalCount);

    if (!stateChanged) {
        return;
    }

    prevHealth = res.health;
    prevExternalCount = res.externalCount;

    logBuffer.add(
        healthToLogLevel(res.health),
        "Scan #%lu: %s (%u ext/%u tot)",
        static_cast<unsigned long>(res.scanCount),
        I2CBus::healthToString(res.health),
        res.externalCount,
        res.totalCount);

    for (uint8_t i = 0; i < res.totalCount; ++i) {
        const I2CDeviceInfo& dev = res.devices[i];
        if (dev.isOnboard) {
            continue;
        }
        if (dev.hasChipId) {
            logBuffer.add(LogLevel::INFO, "0x%02X %s [ID:%02X]", dev.address, dev.name, dev.chipId);
        } else {
            logBuffer.add(LogLevel::INFO, "0x%02X %s", dev.address, dev.name);
        }
    }
}

void renderUi(const I2CScanResult& scan) {
    TestCardInfo cards[TestManager::MAX_TESTERS];
    const size_t cardCount = testManager.collectCards(cards, TestManager::MAX_TESTERS);
    uiManager.renderIfNeeded(scan, logBuffer, cards, cardCount, touch.status());
}

void handleUiAction(UiAction action, uint32_t nowMs) {
    switch (action) {
        case UiAction::NONE:
            return;
        case UiAction::NAV_HOME:
            uiManager.setScreen(ScreenId::HOME);
            return;
        case UiAction::NAV_SCANNER:
            uiManager.setScreen(ScreenId::SCANNER);
            return;
        case UiAction::NAV_TESTS:
            uiManager.setScreen(ScreenId::TESTS);
            return;
        case UiAction::NAV_LOG:
            uiManager.setScreen(ScreenId::LOG);
            return;
        case UiAction::NAV_DIAGNOSTIC:
            uiManager.setScreen(ScreenId::DIAGNOSTIC);
            return;
        case UiAction::RESCAN: {
            lastScanMs = nowMs;
            const I2CScanResult& scan = i2cBus.scan();
            logScanSummary(scan, true);
            tryRecoverTouch(nowMs, scan);
            testManager.onScanResult(scan, logBuffer);
            uiManager.markDirty();
            return;
        }
        case UiAction::MANUAL_TEST:
            if (!isBusShorted(i2cBus.lastResult().health) && testManager.activeCount() == 0) {
                logBuffer.add(LogLevel::WARN, "Nenhum modulo pronto para testar");
            } else {
                testManager.runManualTests(logBuffer);
            }
            uiManager.markDirty();
            return;
        case UiAction::TESTS_PREV:
            uiManager.changeTestsPage(-1, testManager.activeCount());
            return;
        case UiAction::TESTS_NEXT:
            uiManager.changeTestsPage(1, testManager.activeCount());
            return;
        case UiAction::LOG_UP:
            uiManager.scrollLog(3, logBuffer.count());
            return;
        case UiAction::LOG_DOWN:
            uiManager.scrollLog(-3, logBuffer.count());
            return;
        case UiAction::LOG_CLEAR:
            logBuffer.clear();
            uiManager.markDirty();
            return;
        case UiAction::RECHECK_BUS: {
            lastScanMs = nowMs;
            const BusHealth lineHealth = i2cBus.recheckLines();
            logBuffer.add(
                healthToLogLevel(lineHealth),
                "Re-check bus: %s",
                I2CBus::healthToString(lineHealth));
            if (!isBusShorted(lineHealth) && !touch.isAvailable()) {
                hasAttemptedTouchRecovery = true;
                lastTouchRecoveryMs = nowMs;
                if (touch.begin()) {
                    logBuffer.add(LogLevel::OK, "Touch FT6336 OK (0x%02X)", TOUCH_I2C_ADDR);
                } else if (touch.hasAddressConflict()) {
                    logBuffer.add(LogLevel::ERR, "Conflito 0x%02X: modulo externo trava touch", TOUCH_I2C_ADDR);
                } else {
                    logBuffer.add(LogLevel::WARN, "Touch FT6336 nao detectado");
                }
            }
            const I2CScanResult& scan = i2cBus.scan();
            logScanSummary(scan, true);
            testManager.onScanResult(scan, logBuffer);
            uiManager.markDirty();
            return;
        }
    }
}

}  // namespace

void setup() {
    Serial.begin(SERIAL_BAUD);

    uiManager.begin();
    logBuffer.add(LogLevel::INFO, "CYD ESP32-S3 I2C Tester boot");

    testManager.registerTester(&ssd1306Tester);
    testManager.registerTester(&bme280Tester);
    testManager.registerTester(&bmp280Tester);
    testManager.registerTester(&lcdPcf8574Tester);
    testManager.registerTester(&mpu6050Tester);
    testManager.registerTester(&ds3231Tester);
    testManager.registerTester(&ads1115Tester);
    testManager.registerTester(&bh1750Tester);
    testManager.registerTester(&ina219Tester);
    testManager.registerTester(&sht3xTester);
    testManager.registerTester(&eeprom24cTester);

    const BusHealth bootHealth = i2cBus.begin();
    logBuffer.add(
        healthToLogLevel(bootHealth),
        "I2C SDA=%u SCL=%u: %s",
        PIN_I2C_SDA,
        PIN_I2C_SCL,
        I2CBus::healthToString(bootHealth));

    if (!isBusShorted(bootHealth)) {
        if (touch.begin()) {
            logBuffer.add(LogLevel::OK, "Touch FT6336 OK (0x%02X)", TOUCH_I2C_ADDR);
        } else if (touch.hasAddressConflict()) {
            logBuffer.add(LogLevel::ERR, "Conflito 0x%02X: modulo externo trava touch", TOUCH_I2C_ADDR);
        } else {
            logBuffer.add(LogLevel::WARN, "Touch FT6336 nao detectado");
        }
    } else {
        logBuffer.add(LogLevel::WARN, "Touch ignorado: curto I2C");
    }

    const I2CScanResult& scan = i2cBus.scan();
    logScanSummary(scan, true);
    testManager.onScanResult(scan, logBuffer);
    renderUi(scan);

    lastScanMs = millis();
}

void loop() {
    const uint32_t now = millis();
    if (!isBusShorted(i2cBus.lastResult().health)) {
        TouchPoint pt{};
        if (touch.pollTap(now, pt)) {
            handleUiAction(uiManager.hitTest(pt.x, pt.y), now);
        }
    }

    if (now - lastScanMs >= SCAN_INTERVAL_MS) {
        lastScanMs = now;
        const I2CScanResult& scan = i2cBus.scan();
        logScanSummary(scan, false);
        tryRecoverTouch(now, scan);
        testManager.onScanResult(scan, logBuffer);
    } else if (!touch.isAvailable()) {
        tryRecoverTouch(now, i2cBus.lastResult());
    }

    testManager.update(now, logBuffer);
    renderUi(i2cBus.lastResult());
}
