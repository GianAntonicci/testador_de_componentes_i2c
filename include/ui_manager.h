#pragma once

#include <TFT_eSPI.h>

#include <cstddef>
#include <cstdint>

#include "i2c_bus.h"
#include "log_buffer.h"
#include "touch_ft6336.h"

enum class ScreenId : uint8_t {
    HOME,
    SCANNER,
    TESTS,
    LOG,
    DIAGNOSTIC,
};

enum class UiAction : uint8_t {
    NONE,
    NAV_HOME,
    NAV_SCANNER,
    NAV_TESTS,
    NAV_LOG,
    NAV_DIAGNOSTIC,
    RESCAN,
    MANUAL_TEST,
    TESTS_PREV,
    TESTS_NEXT,
    LOG_UP,
    LOG_DOWN,
    LOG_CLEAR,
    RECHECK_BUS,
};

struct TestCardInfo {
    char title[24] = {0};
    char detail[36] = {0};
    bool ready = false;
};

struct TouchButton {
    int16_t x = 0;
    int16_t y = 0;
    int16_t w = 0;
    int16_t h = 0;
    UiAction action = UiAction::NONE;
};

class UiManager {
public:
    void begin();
    void setScreen(ScreenId screen);
    ScreenId currentScreen() const;
    void markDirty();

    void renderIfNeeded(
        const I2CScanResult& scan,
        const LogBuffer& log,
        const TestCardInfo* cards,
        size_t cardCount,
        const TouchStatus& touchStatus);

    UiAction hitTest(int16_t x, int16_t y) const;
    void scrollLog(int8_t delta, size_t totalEntries);
    void changeTestsPage(int8_t delta, size_t totalCards);

private:
    static constexpr size_t MAX_BUTTONS = 8;
    static constexpr size_t LOG_VISIBLE_LINES = 10;
    static constexpr size_t TESTS_PER_PAGE = 3;

    void clearButtons();
    void registerButton(int16_t x, int16_t y, int16_t w, int16_t h, UiAction action);
    void drawActionButton(
        int16_t x,
        int16_t y,
        int16_t w,
        int16_t h,
        const char* label,
        UiAction action,
        uint16_t bgColor,
        uint16_t borderColor);

    void drawHeader(BusHealth health, bool drawChrome);
    void drawStatusBadge(BusHealth health);

    void drawHome(
        const I2CScanResult& scan,
        size_t logCount,
        const TestCardInfo* cards,
        size_t cardCount,
        const TouchStatus& touchStatus);
    void drawScanner(const I2CScanResult& scan, bool drawButtons);
    void drawTests(const TestCardInfo* cards, size_t cardCount, bool drawButtons);
    void drawLog(const LogBuffer& log, bool drawButtons);
    void drawDiagnostic(const I2CScanResult& scan, const TouchStatus& touchStatus, bool drawButtons);

    static uint32_t hashCards(const TestCardInfo* cards, size_t cardCount);

    TFT_eSPI tft_;
    ScreenId currentScreen_ = ScreenId::HOME;
    bool dirty_ = true;
    bool fullRedraw_ = true;

    TouchButton buttons_[MAX_BUTTONS] = {};
    size_t buttonCount_ = 0;
    size_t logScrollOffset_ = 0;
    size_t testsPage_ = 0;
    bool testsPagedMode_ = false;

    uint32_t lastScanCount_ = 0xFFFFFFFFUL;
    BusHealth lastHealth_ = BusHealth::NO_DEVICES;
    bool lastSdaHigh_ = true;
    bool lastSclHigh_ = true;
    uint8_t lastTotalCount_ = 0xFF;
    uint8_t lastExternalCount_ = 0xFF;
    uint32_t lastErrorCount_ = 0xFFFFFFFFUL;
    uint32_t lastLogRev_ = 0xFFFFFFFFUL;
    size_t lastCardCount_ = 0xFFFF;
    uint32_t lastCardsHash_ = 0;
    bool lastTouchAvailable_ = true;
    bool lastTouchConflict_ = false;
    uint32_t lastTouchErrors_ = 0xFFFFFFFFUL;
};
