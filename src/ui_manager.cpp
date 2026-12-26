#include "ui_manager.h"

#include <Arduino.h>

#include <cstdio>
#include <cstring>

#include "board_config.h"

namespace {

constexpr int16_t HEADER_H = 28;

// Pure-black background tones + function-coded RGB565 button palette
constexpr uint16_t COL_BG = 0x0000;
constexpr uint16_t COL_HEADER = 0x0841;
constexpr uint16_t COL_SURFACE = 0x1082;
constexpr uint16_t COL_BORDER = 0x3186;
constexpr uint16_t COL_BTN = 0x18E3;
constexpr uint16_t COL_BTN_BORDER = 0x6B4D;
constexpr uint16_t COL_TEXT = 0xFFFF;
constexpr uint16_t COL_MUTED = 0xBDF7;
constexpr uint16_t COL_ACCENT = 0x3DFF;
constexpr uint16_t COL_OK = 0x2668;
constexpr uint16_t COL_WARN = 0xFD20;
constexpr uint16_t COL_ERR = 0xF9A6;
constexpr uint16_t COL_PURPLE = 0xC33F;
constexpr uint16_t COL_TERM_BG = 0x0000;

// Distinct button fill colors by function
constexpr uint16_t COL_BTN_SCAN_BG = 0x0250;    // Deep blue
constexpr uint16_t COL_BTN_TEST_BG = 0x0344;    // Deep emerald green
constexpr uint16_t COL_BTN_LOG_BG = 0x6200;     // Deep amber/orange
constexpr uint16_t COL_BTN_DIAG_BG = 0x4810;    // Deep purple
constexpr uint16_t COL_BTN_UP_BG = 0x02B0;      // Deep teal
constexpr uint16_t COL_BTN_DOWN_BG = 0x2190;    // Deep indigo
constexpr uint16_t COL_BTN_CLEAR_BG = 0x6000;   // Deep crimson

const char* screenTitle(ScreenId screen) {
    switch (screen) {
        case ScreenId::HOME:
            return "I2C TESTER";
        case ScreenId::SCANNER:
            return "SCANNER I2C";
        case ScreenId::TESTS:
            return "TESTES";
        case ScreenId::LOG:
            return "SERIAL LOG";
        case ScreenId::DIAGNOSTIC:
            return "DIAGNOSTICO";
    }
    return "I2C TESTER";
}

uint16_t logLevelColor(LogLevel level) {
    switch (level) {
        case LogLevel::INFO:
            return COL_TEXT;
        case LogLevel::OK:
            return COL_OK;
        case LogLevel::WARN:
            return COL_WARN;
        case LogLevel::ERR:
            return COL_ERR;
    }
    return COL_TEXT;
}

void badgeStyle(BusHealth health, const char*& text, uint16_t& bg, uint16_t& fg) {
    switch (health) {
        case BusHealth::OK:
            text = "I2C OK";
            bg = COL_OK;
            fg = TFT_BLACK;
            return;
        case BusHealth::NO_DEVICES:
            text = "SEM DISP.";
            bg = COL_WARN;
            fg = TFT_BLACK;
            return;
        case BusHealth::SHORT_SDA:
            text = "CURTO SDA";
            bg = COL_ERR;
            fg = COL_TEXT;
            return;
        case BusHealth::SHORT_SCL:
            text = "CURTO SCL";
            bg = COL_ERR;
            fg = COL_TEXT;
            return;
        case BusHealth::SHORT_BOTH:
            text = "CURTO BUS";
            bg = COL_ERR;
            fg = COL_TEXT;
            return;
        case BusHealth::BUS_ERROR:
            text = "ERRO BUS";
            bg = COL_ERR;
            fg = COL_TEXT;
            return;
    }
    text = "ERRO";
    bg = COL_ERR;
    fg = COL_TEXT;
}

}  // namespace

void UiManager::begin() {
    pinMode(PIN_TFT_BL, OUTPUT);
    digitalWrite(PIN_TFT_BL, HIGH);

    tft_.init();
    tft_.setRotation(1);
    tft_.fillScreen(COL_BG);

    currentScreen_ = ScreenId::HOME;
    dirty_ = true;
    fullRedraw_ = true;
    logScrollOffset_ = 0;

    const I2CScanResult emptyScan{};
    const TouchStatus emptyTouch{};
    clearButtons();
    drawHeader(emptyScan.health, true);
    drawHome(emptyScan, 0, nullptr, 0, emptyTouch);

    // Keep dirty so the first renderIfNeeded() syncs with live state
    dirty_ = true;
    fullRedraw_ = false;
}

void UiManager::setScreen(ScreenId screen) {
    if (screen == currentScreen_) {
        return;
    }
    currentScreen_ = screen;
    if (screen == ScreenId::LOG) {
        logScrollOffset_ = 0;
    } else if (screen == ScreenId::TESTS) {
        testsPage_ = 0;
    }
    dirty_ = true;
    fullRedraw_ = true;
}

ScreenId UiManager::currentScreen() const {
    return currentScreen_;
}

void UiManager::markDirty() {
    dirty_ = true;
}

void UiManager::renderIfNeeded(
    const I2CScanResult& scan,
    const LogBuffer& log,
    const TestCardInfo* cards,
    size_t cardCount,
    const TouchStatus& touchStatus) {
    const uint32_t cardsHash = hashCards(cards, cardCount);

    const bool healthChanged = (scan.health != lastHealth_);
    const bool scanChanged =
        (scan.scanCount != lastScanCount_) ||
        healthChanged ||
        (scan.sdaHigh != lastSdaHigh_) ||
        (scan.sclHigh != lastSclHigh_) ||
        (scan.totalCount != lastTotalCount_) ||
        (scan.externalCount != lastExternalCount_) ||
        (scan.errorCount != lastErrorCount_);
    const bool logChanged = (log.revision() != lastLogRev_);
    const bool cardsChanged = (cardCount != lastCardCount_) || (cardsHash != lastCardsHash_);
    const bool touchChanged =
        (touchStatus.available != lastTouchAvailable_) ||
        (touchStatus.addressConflict != lastTouchConflict_) ||
        (touchStatus.errorCount != lastTouchErrors_);

    const bool testsLayoutChanged =
        (currentScreen_ == ScreenId::TESTS) && ((cardCount > TESTS_PER_PAGE) != testsPagedMode_);
    if (testsLayoutChanged) {
        fullRedraw_ = true;
    }

    bool bodyNeedsRedraw = dirty_ || fullRedraw_;
    if (!bodyNeedsRedraw) {
        switch (currentScreen_) {
            case ScreenId::HOME:
                bodyNeedsRedraw = scanChanged || logChanged || cardsChanged || touchChanged;
                break;
            case ScreenId::SCANNER:
                bodyNeedsRedraw = scanChanged;
                break;
            case ScreenId::DIAGNOSTIC:
                bodyNeedsRedraw = scanChanged || touchChanged;
                break;
            case ScreenId::TESTS:
                bodyNeedsRedraw = cardsChanged;
                break;
            case ScreenId::LOG:
                bodyNeedsRedraw = logChanged;
                break;
        }
    }

    if (!bodyNeedsRedraw && !healthChanged) {
        return;
    }

    if (fullRedraw_) {
        tft_.fillScreen(COL_BG);
        clearButtons();
        drawHeader(scan.health, true);
    } else if (healthChanged) {
        drawStatusBadge(scan.health);
    }

    if (bodyNeedsRedraw) {
        const bool rebuildButtons = fullRedraw_;
        if (currentScreen_ == ScreenId::HOME) {
            clearButtons();
            drawHome(scan, log.count(), cards, cardCount, touchStatus);
        } else {
            switch (currentScreen_) {
                case ScreenId::SCANNER:
                    drawScanner(scan, rebuildButtons);
                    break;
                case ScreenId::TESTS:
                    drawTests(cards, cardCount, rebuildButtons);
                    break;
                case ScreenId::LOG:
                    drawLog(log, rebuildButtons);
                    break;
                case ScreenId::DIAGNOSTIC:
                    drawDiagnostic(scan, touchStatus, rebuildButtons);
                    break;
                case ScreenId::HOME:
                    break;
            }
        }
    }

    lastScanCount_ = scan.scanCount;
    lastHealth_ = scan.health;
    lastSdaHigh_ = scan.sdaHigh;
    lastSclHigh_ = scan.sclHigh;
    lastTotalCount_ = scan.totalCount;
    lastExternalCount_ = scan.externalCount;
    lastErrorCount_ = scan.errorCount;
    lastLogRev_ = log.revision();
    lastCardCount_ = cardCount;
    lastCardsHash_ = cardsHash;
    lastTouchAvailable_ = touchStatus.available;
    lastTouchConflict_ = touchStatus.addressConflict;
    lastTouchErrors_ = touchStatus.errorCount;
    dirty_ = false;
    fullRedraw_ = false;
}

UiAction UiManager::hitTest(int16_t x, int16_t y) const {
    for (size_t i = 0; i < buttonCount_; ++i) {
        const TouchButton& btn = buttons_[i];
        if (x >= btn.x && x < (btn.x + btn.w) && y >= btn.y && y < (btn.y + btn.h)) {
            return btn.action;
        }
    }
    return UiAction::NONE;
}

void UiManager::scrollLog(int8_t delta, size_t totalEntries) {
    const size_t maxOffset =
        (totalEntries > LOG_VISIBLE_LINES) ? (totalEntries - LOG_VISIBLE_LINES) : 0;

    int32_t nextOffset = static_cast<int32_t>(logScrollOffset_) + static_cast<int32_t>(delta);
    if (nextOffset < 0) {
        nextOffset = 0;
    } else if (nextOffset > static_cast<int32_t>(maxOffset)) {
        nextOffset = static_cast<int32_t>(maxOffset);
    }

    if (static_cast<size_t>(nextOffset) != logScrollOffset_) {
        logScrollOffset_ = static_cast<size_t>(nextOffset);
        dirty_ = true;
    }
}

void UiManager::changeTestsPage(int8_t delta, size_t totalCards) {
    const size_t totalPages =
        (totalCards == 0) ? 1 : ((totalCards + TESTS_PER_PAGE - 1) / TESTS_PER_PAGE);
    int32_t nextPage = static_cast<int32_t>(testsPage_) + static_cast<int32_t>(delta);
    if (nextPage < 0) {
        nextPage = 0;
    } else if (nextPage >= static_cast<int32_t>(totalPages)) {
        nextPage = static_cast<int32_t>(totalPages - 1);
    }

    if (static_cast<size_t>(nextPage) != testsPage_) {
        testsPage_ = static_cast<size_t>(nextPage);
        dirty_ = true;
    }
}

void UiManager::clearButtons() {
    buttonCount_ = 0;
}

void UiManager::registerButton(int16_t x, int16_t y, int16_t w, int16_t h, UiAction action) {
    if (buttonCount_ >= MAX_BUTTONS) {
        return;
    }
    buttons_[buttonCount_++] = TouchButton{x, y, w, h, action};
}

void UiManager::drawActionButton(
    int16_t x,
    int16_t y,
    int16_t w,
    int16_t h,
    const char* label,
    UiAction action,
    uint16_t bgColor,
    uint16_t borderColor) {
    tft_.fillRoundRect(x, y, w, h, 5, bgColor);
    tft_.drawRoundRect(x, y, w, h, 5, borderColor);
    tft_.setTextDatum(MC_DATUM);
    tft_.setTextColor(COL_TEXT, bgColor);
    tft_.drawString(label, x + w / 2, y + h / 2, 2);
    tft_.setTextDatum(TL_DATUM);

    registerButton(x, y, w, h, action);
}

void UiManager::drawHeader(BusHealth health, bool drawChrome) {
    if (drawChrome) {
        tft_.fillRect(0, 0, SCREEN_WIDTH, HEADER_H, COL_HEADER);
        tft_.drawFastHLine(0, HEADER_H - 1, SCREEN_WIDTH, COL_BORDER);

        if (currentScreen_ == ScreenId::HOME) {
            tft_.setTextDatum(ML_DATUM);
            tft_.setTextColor(COL_ACCENT, COL_HEADER);
            tft_.drawString(screenTitle(currentScreen_), 10, HEADER_H / 2, 2);
            tft_.setTextDatum(TL_DATUM);
        } else {
            tft_.fillRoundRect(4, 3, 76, 22, 4, COL_BTN);
            tft_.drawRoundRect(4, 3, 76, 22, 4, COL_BTN_BORDER);
            tft_.setTextDatum(MC_DATUM);
            tft_.setTextColor(COL_TEXT, COL_BTN);
            tft_.drawString("< VOLTAR", 42, 14, 1);
            registerButton(4, 3, 76, 22, UiAction::NAV_HOME);

            tft_.setTextDatum(ML_DATUM);
            tft_.setTextColor(COL_TEXT, COL_HEADER);
            tft_.drawString(screenTitle(currentScreen_), 88, HEADER_H / 2, 2);
            tft_.setTextDatum(TL_DATUM);
        }
    }

    drawStatusBadge(health);
}

void UiManager::drawStatusBadge(BusHealth health) {
    const char* text = nullptr;
    uint16_t bg = COL_ERR;
    uint16_t fg = COL_TEXT;
    badgeStyle(health, text, bg, fg);

    constexpr int16_t bx = 222;
    constexpr int16_t by = 4;
    constexpr int16_t bw = 94;
    constexpr int16_t bh = 20;

    tft_.fillRoundRect(bx, by, bw, bh, 4, bg);
    tft_.setTextDatum(MC_DATUM);
    tft_.setTextColor(fg, bg);
    tft_.drawString(text, bx + bw / 2, by + bh / 2, 1);
    tft_.setTextDatum(TL_DATUM);
}

void UiManager::drawHome(
    const I2CScanResult& scan,
    size_t logCount,
    const TestCardInfo* cards,
    size_t cardCount,
    const TouchStatus& touchStatus) {
    char subScanner[28];
    if (scan.externalCount > 0) {
        std::snprintf(subScanner, sizeof(subScanner), "%u ext / %u total", scan.externalCount, scan.totalCount);
    } else {
        std::snprintf(subScanner, sizeof(subScanner), "0 ext (%u int)", scan.totalCount);
    }

    char subTests[28];
    if (cardCount > 0) {
        std::snprintf(subTests, sizeof(subTests), "%u ativo(s)", static_cast<unsigned>(cardCount));
    } else {
        std::snprintf(subTests, sizeof(subTests), "Nenhum ativo");
    }

    char subLog[28];
    std::snprintf(subLog, sizeof(subLog), "%u evento(s)", static_cast<unsigned>(logCount));

    char subDiag[28];
    uint16_t subDiagColor = COL_MUTED;
    if (touchStatus.addressConflict) {
        std::snprintf(subDiag, sizeof(subDiag), "CONFLITO 0x%02X", TOUCH_I2C_ADDR);
        subDiagColor = COL_ERR;
    } else if (!touchStatus.available) {
        std::snprintf(
            subDiag,
            sizeof(subDiag),
            "TOUCH OFF (%lu)",
            static_cast<unsigned long>(touchStatus.errorCount));
        subDiagColor = COL_ERR;
    } else {
        std::snprintf(subDiag, sizeof(subDiag), "SDA:%c  SCL:%c",
                      scan.sdaHigh ? 'H' : 'L',
                      scan.sclHigh ? 'H' : 'L');
    }

    struct HomeTile {
        int16_t x;
        int16_t y;
        const char* title;
        const char* subtitle;
        uint16_t bg;
        uint16_t accent;
        uint16_t subtitleColor;
        UiAction action;
    };

    constexpr int16_t tileW = 145;
    constexpr int16_t tileH = 91;
    const HomeTile tiles[4] = {
        {10, 38, "SCANNER I2C", subScanner, COL_BTN_SCAN_BG, COL_ACCENT, COL_MUTED, UiAction::NAV_SCANNER},
        {165, 38, "TESTES", subTests, COL_BTN_TEST_BG, COL_OK, COL_MUTED, UiAction::NAV_TESTS},
        {10, 139, "SERIAL LOG", subLog, COL_BTN_LOG_BG, COL_WARN, COL_MUTED, UiAction::NAV_LOG},
        {165, 139, "DIAGNOSTICO", subDiag, COL_BTN_DIAG_BG, COL_PURPLE, subDiagColor, UiAction::NAV_DIAGNOSTIC},
    };

    for (const HomeTile& tile : tiles) {
        tft_.fillRoundRect(tile.x, tile.y, tileW, tileH, 6, tile.bg);
        tft_.drawRoundRect(tile.x, tile.y, tileW, tileH, 6, tile.accent);
        tft_.fillRect(tile.x + 1, tile.y + 1, tileW - 2, 4, tile.accent);

        tft_.setTextDatum(MC_DATUM);
        tft_.setTextColor(COL_TEXT, tile.bg);
        tft_.drawString(tile.title, tile.x + tileW / 2, tile.y + 36, 2);

        tft_.setTextColor(tile.subtitleColor, tile.bg);
        tft_.drawString(tile.subtitle, tile.x + tileW / 2, tile.y + 64, 2);
        tft_.setTextDatum(TL_DATUM);

        registerButton(tile.x, tile.y, tileW, tileH, tile.action);
    }
}

void UiManager::drawScanner(const I2CScanResult& scan, bool drawButtons) {
    constexpr int16_t listY = HEADER_H + 4;
    constexpr int16_t listH = 162;

    tft_.fillRect(0, listY, SCREEN_WIDTH, listH, COL_BG);

    if (scan.totalCount == 0) {
        tft_.setTextDatum(MC_DATUM);
        tft_.setTextColor(COL_MUTED, COL_BG);
        tft_.drawString("Nenhum dispositivo I2C encontrado", SCREEN_WIDTH / 2, listY + listH / 2, 2);
        tft_.setTextDatum(TL_DATUM);
    } else {
        constexpr uint8_t MAX_ROWS = 8;
        constexpr int16_t rowH = 19;
        const uint8_t rowsToDraw = (scan.totalCount > MAX_ROWS) ? (MAX_ROWS - 1) : scan.totalCount;

        for (uint8_t i = 0; i < rowsToDraw; ++i) {
            const I2CDeviceInfo& dev = scan.devices[i];
            const int16_t ry = listY + 4 + static_cast<int16_t>(i) * rowH;

            char addrStr[8];
            std::snprintf(addrStr, sizeof(addrStr), "0x%02X", dev.address);

            char label[44];
            if (dev.hasChipId) {
                std::snprintf(label, sizeof(label), "%s [%02X]", dev.name, dev.chipId);
            } else {
                std::snprintf(label, sizeof(label), "%s", dev.name);
            }

            tft_.setTextColor(dev.isOnboard ? COL_MUTED : COL_ACCENT, COL_BG);
            tft_.drawString(addrStr, 10, ry, 2);

            tft_.setTextColor(dev.isOnboard ? COL_MUTED : COL_TEXT, COL_BG);
            tft_.drawString(label, 58, ry, 2);
        }

        if (scan.totalCount > MAX_ROWS) {
            char more[28];
            std::snprintf(more, sizeof(more), "+%u dispositivo(s)...",
                          static_cast<unsigned>(scan.totalCount - rowsToDraw));
            tft_.setTextColor(COL_MUTED, COL_BG);
            tft_.drawString(more, 10, listY + 4 + static_cast<int16_t>(rowsToDraw) * rowH, 2);
        }
    }

    if (drawButtons) {
        drawActionButton(10, 198, 300, 36, "RE-SCAN", UiAction::RESCAN, COL_BTN_SCAN_BG, COL_ACCENT);
    }
}

void UiManager::drawTests(const TestCardInfo* cards, size_t cardCount, bool drawButtons) {
    constexpr int16_t areaY = HEADER_H + 4;
    constexpr int16_t areaH = 162;

    tft_.fillRect(0, areaY, SCREEN_WIDTH, areaH, COL_BG);

    const bool paged = (cardCount > TESTS_PER_PAGE);
    testsPagedMode_ = paged;

    if (cards == nullptr || cardCount == 0) {
        testsPage_ = 0;
        tft_.setTextDatum(MC_DATUM);
        tft_.setTextColor(COL_MUTED, COL_BG);
        tft_.drawString("Nenhum modulo testavel ativo", SCREEN_WIDTH / 2, areaY + 62, 2);
        tft_.drawString("BMP/BME, LCD, OLED, MPU, RTC, etc.", SCREEN_WIDTH / 2, areaY + 90, 1);
        tft_.setTextDatum(TL_DATUM);
    } else {
        const size_t totalPages = (cardCount + TESTS_PER_PAGE - 1) / TESTS_PER_PAGE;
        if (testsPage_ >= totalPages) {
            testsPage_ = totalPages - 1;
        }

        const size_t startIdx = testsPage_ * TESTS_PER_PAGE;
        const size_t remaining = cardCount - startIdx;
        const size_t visible = (remaining > TESTS_PER_PAGE) ? TESTS_PER_PAGE : remaining;

        constexpr int16_t cardH = 48;
        constexpr int16_t cardGap = 5;

        for (size_t i = 0; i < visible; ++i) {
            const TestCardInfo& card = cards[startIdx + i];
            const int16_t cy = areaY + 2 + static_cast<int16_t>(i) * (cardH + cardGap);
            const uint16_t statusCol = card.ready ? COL_OK : COL_WARN;

            tft_.fillRoundRect(10, cy, 300, cardH, 5, COL_SURFACE);
            tft_.drawRoundRect(10, cy, 300, cardH, 5, COL_BORDER);
            tft_.fillRect(11, cy + 2, 4, cardH - 4, statusCol);

            tft_.setTextColor(COL_TEXT, COL_SURFACE);
            tft_.drawString(card.title, 22, cy + 6, 2);

            tft_.setTextDatum(TR_DATUM);
            tft_.setTextColor(statusCol, COL_SURFACE);
            if (paged) {
                char pageTag[28];
                std::snprintf(
                    pageTag,
                    sizeof(pageTag),
                    "OK %u/%u",
                    static_cast<unsigned>(testsPage_ + 1),
                    static_cast<unsigned>(totalPages));
                tft_.drawString(pageTag, 300, cy + 8, 1);
            } else {
                tft_.drawString(card.ready ? "OK" : "AGUARD.", 300, cy + 8, 1);
            }
            tft_.setTextDatum(TL_DATUM);

            tft_.setTextColor(COL_MUTED, COL_SURFACE);
            tft_.drawString(card.detail, 22, cy + 28, 1);
        }
    }

    if (drawButtons) {
        if (paged) {
            drawActionButton(8, 198, 86, 36, "< ANT", UiAction::TESTS_PREV, COL_BTN_UP_BG, COL_ACCENT);
            drawActionButton(102, 198, 116, 36, "TESTAR", UiAction::MANUAL_TEST, COL_BTN_TEST_BG, COL_OK);
            drawActionButton(226, 198, 86, 36, "PROX >", UiAction::TESTS_NEXT, COL_BTN_DOWN_BG, COL_PURPLE);
        } else {
            drawActionButton(10, 198, 300, 36, "TESTAR", UiAction::MANUAL_TEST, COL_BTN_TEST_BG, COL_OK);
        }
    }
}

void UiManager::drawLog(const LogBuffer& log, bool drawButtons) {
    constexpr int16_t boxX = 4;
    constexpr int16_t boxY = HEADER_H + 4;
    constexpr int16_t boxW = 312;
    constexpr int16_t boxH = 162;

    if (drawButtons) {
        tft_.drawRect(boxX, boxY, boxW, boxH, COL_BORDER);
    }
    tft_.fillRect(boxX + 1, boxY + 1, boxW - 2, boxH - 2, COL_TERM_BG);

    const size_t total = log.count();
    const size_t maxOffset = (total > LOG_VISIBLE_LINES) ? (total - LOG_VISIBLE_LINES) : 0;
    if (logScrollOffset_ > maxOffset) {
        logScrollOffset_ = maxOffset;
    }

    if (total == 0) {
        tft_.setTextDatum(MC_DATUM);
        tft_.setTextColor(COL_MUTED, COL_TERM_BG);
        tft_.drawString("Log vazio", SCREEN_WIDTH / 2, boxY + boxH / 2, 2);
        tft_.setTextDatum(TL_DATUM);
    } else {
        const size_t visible = (total < LOG_VISIBLE_LINES) ? total : LOG_VISIBLE_LINES;
        constexpr int16_t lineH = 15;
        constexpr int16_t startY = boxY + 6;

        LogEntry entry{};
        for (size_t row = 0; row < visible; ++row) {
            const size_t idxFromNewest = logScrollOffset_ + (visible - 1 - row);
            if (!log.getFromNewest(idxFromNewest, entry)) {
                continue;
            }
            const int16_t ly = startY + static_cast<int16_t>(row) * lineH;
            tft_.setTextColor(logLevelColor(entry.level), COL_TERM_BG);
            tft_.drawString(entry.text, boxX + 5, ly, 1);
        }
    }

    if (drawButtons) {
        drawActionButton(8, 200, 96, 34, "SUBIR", UiAction::LOG_UP, COL_BTN_UP_BG, COL_ACCENT);
        drawActionButton(112, 200, 96, 34, "DESCER", UiAction::LOG_DOWN, COL_BTN_DOWN_BG, COL_PURPLE);
        drawActionButton(216, 200, 96, 34, "LIMPAR", UiAction::LOG_CLEAR, COL_BTN_CLEAR_BG, COL_ERR);
    }
}

void UiManager::drawDiagnostic(
    const I2CScanResult& scan,
    const TouchStatus& touchStatus,
    bool drawButtons) {
    constexpr int16_t panelX = 10;
    constexpr int16_t panelY = HEADER_H + 6;
    constexpr int16_t panelW = 300;
    constexpr int16_t panelH = 156;

    tft_.fillRoundRect(panelX, panelY, panelW, panelH, 6, COL_SURFACE);
    tft_.drawRoundRect(panelX, panelY, panelW, panelH, 6, COL_BORDER);

    char line[44];
    int16_t y = panelY + 6;
    constexpr int16_t step = 21;

    std::snprintf(line, sizeof(line), "Status: %s", I2CBus::healthToString(scan.health));
    tft_.setTextColor(COL_TEXT, COL_SURFACE);
    tft_.drawString(line, panelX + 12, y, 2);
    y += step;

    std::snprintf(line, sizeof(line), "SDA (GPIO %u): %s", PIN_I2C_SDA, scan.sdaHigh ? "HIGH" : "LOW");
    tft_.setTextColor(scan.sdaHigh ? COL_OK : COL_ERR, COL_SURFACE);
    tft_.drawString(line, panelX + 12, y, 2);
    y += step;

    std::snprintf(line, sizeof(line), "SCL (GPIO %u): %s", PIN_I2C_SCL, scan.sclHigh ? "HIGH" : "LOW");
    tft_.setTextColor(scan.sclHigh ? COL_OK : COL_ERR, COL_SURFACE);
    tft_.drawString(line, panelX + 12, y, 2);
    y += step;

    std::snprintf(line, sizeof(line), "Clock: %lu kHz   Timeout: %u ms",
                  static_cast<unsigned long>(I2C_CLOCK_HZ / 1000UL),
                  static_cast<unsigned>(I2C_TIMEOUT_MS));
    tft_.setTextColor(COL_MUTED, COL_SURFACE);
    tft_.drawString(line, panelX + 12, y, 2);
    y += step;

    std::snprintf(line, sizeof(line), "Scans: %lu   Erros: %lu",
                  static_cast<unsigned long>(scan.scanCount),
                  static_cast<unsigned long>(scan.errorCount));
    tft_.setTextColor(scan.errorCount > 0 ? COL_WARN : COL_TEXT, COL_SURFACE);
    tft_.drawString(line, panelX + 12, y, 2);
    y += step;

    std::snprintf(line, sizeof(line), "Disp.: %u ext / %u total", scan.externalCount, scan.totalCount);
    tft_.setTextColor(COL_ACCENT, COL_SURFACE);
    tft_.drawString(line, panelX + 12, y, 2);
    y += step;

    if (touchStatus.addressConflict) {
        std::snprintf(line, sizeof(line), "Touch: CONFLITO 0x%02X (AHT?)", TOUCH_I2C_ADDR);
        tft_.setTextColor(COL_ERR, COL_SURFACE);
    } else if (touchStatus.available) {
        if (touchStatus.errorCount > 0) {
            std::snprintf(
                line,
                sizeof(line),
                "Touch FT6336: OK (err: %lu)",
                static_cast<unsigned long>(touchStatus.errorCount));
            tft_.setTextColor(COL_WARN, COL_SURFACE);
        } else {
            std::snprintf(line, sizeof(line), "Touch FT6336: OK");
            tft_.setTextColor(COL_OK, COL_SURFACE);
        }
    } else {
        std::snprintf(
            line,
            sizeof(line),
            "Touch FT6336: OFF (err: %lu)",
            static_cast<unsigned long>(touchStatus.errorCount));
        tft_.setTextColor(COL_ERR, COL_SURFACE);
    }
    tft_.drawString(line, panelX + 12, y, 2);

    if (drawButtons) {
        drawActionButton(10, 198, 300, 36, "RE-CHECK", UiAction::RECHECK_BUS, COL_BTN_DIAG_BG, COL_PURPLE);
    }
}

uint32_t UiManager::hashCards(const TestCardInfo* cards, size_t cardCount) {
    uint32_t hash = 2166136261UL;
    auto mix = [&hash](uint8_t byte) {
        hash ^= byte;
        hash *= 16777619UL;
    };

    mix(static_cast<uint8_t>(cardCount & 0xFF));
    if (cards == nullptr) {
        return hash;
    }

    for (size_t i = 0; i < cardCount; ++i) {
        mix(cards[i].ready ? 1 : 0);
        for (const char* p = cards[i].title; *p != '\0'; ++p) {
            mix(static_cast<uint8_t>(*p));
        }
        mix(0xFF);
        for (const char* p = cards[i].detail; *p != '\0'; ++p) {
            mix(static_cast<uint8_t>(*p));
        }
        mix(0xFE);
    }
    return hash;
}
