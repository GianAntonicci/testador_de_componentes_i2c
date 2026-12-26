#pragma once

#include <cstdint>

struct TouchPoint {
    int16_t x = 0;
    int16_t y = 0;
    bool pressed = false;
};

class TouchFT6336 {
public:
    bool begin();
    bool pollTap(uint32_t nowMs, TouchPoint& out);
    bool isAvailable() const;

private:
    static constexpr int32_t POLL_INTERVAL_MS = 30;
    static constexpr int32_t TAP_DEBOUNCE_MS = 220;

    bool available_ = false;
    bool wasPressed_ = false;
    bool hasPolled_ = false;
    bool hasTapped_ = false;
    uint32_t lastPollMs_ = 0;
    uint32_t lastTapMs_ = 0;
};
