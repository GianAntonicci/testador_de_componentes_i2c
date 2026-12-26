#pragma once

#include <cstdint>

struct TouchPoint {
    int16_t x = 0;
    int16_t y = 0;
    bool pressed = false;
};

struct TouchStatus {
    bool available = false;
    bool addressConflict = false;
    uint32_t errorCount = 0;
};

class TouchFT6336 {
public:
    bool begin();
    bool pollTap(uint32_t nowMs, TouchPoint& out);
    bool isAvailable() const;
    bool hasAddressConflict() const;
    uint32_t errorCount() const;
    TouchStatus status() const;

private:
    static constexpr int32_t POLL_INTERVAL_MS = 30;
    static constexpr int32_t TAP_DEBOUNCE_MS = 220;
    static constexpr uint8_t MAX_CONSECUTIVE_ERRORS = 5;

    void recordReadError();

    bool available_ = false;
    bool addressConflict_ = false;
    bool wasPressed_ = false;
    bool hasPolled_ = false;
    bool hasTapped_ = false;
    uint32_t lastPollMs_ = 0;
    uint32_t lastTapMs_ = 0;
    uint8_t consecutiveErrors_ = 0;
    uint32_t totalErrors_ = 0;
};
