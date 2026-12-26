#include "touch_ft6336.h"

#include <Arduino.h>
#include <Wire.h>

#include "board_config.h"

namespace {

constexpr uint8_t REG_TD_STATUS = 0x02;
constexpr uint8_t NUM_TOUCH_REGS = 5;
constexpr uint8_t EVENT_FLAG_LIFT_UP = 0x01;
constexpr uint32_t RESET_LOW_MS = 10;
constexpr uint32_t RESET_RECOVERY_MAX_MS = 300;
constexpr uint32_t RESET_POLL_STEP_MS = 10;

int16_t clampCoord(int16_t value, uint16_t limit) {
    if (value < 0) {
        return 0;
    }
    const int16_t maxVal = static_cast<int16_t>(limit) - 1;
    return (value > maxVal) ? maxVal : value;
}

}  // namespace

bool TouchFT6336::begin() {
    available_ = false;
    addressConflict_ = false;
    wasPressed_ = false;
    hasPolled_ = false;
    hasTapped_ = false;
    lastPollMs_ = 0;
    lastTapMs_ = 0;
    consecutiveErrors_ = 0;

    Wire.begin(PIN_TOUCH_SDA, PIN_TOUCH_SCL);
    Wire.setClock(I2C_CLOCK_HZ);
    Wire.setTimeOut(I2C_TIMEOUT_MS);

    pinMode(PIN_TOUCH_INT, INPUT_PULLUP);
    pinMode(PIN_TOUCH_RST, OUTPUT);
    digitalWrite(PIN_TOUCH_RST, LOW);
    delay(RESET_LOW_MS);

    // While FT6336 is held in reset, 0x38 must not ACK.
    // An ACK here indicates an external I2C device (e.g. AHT10/AHT20) colliding on 0x38.
    Wire.beginTransmission(TOUCH_I2C_ADDR);
    if (Wire.endTransmission(true) == 0) {
        addressConflict_ = true;
        digitalWrite(PIN_TOUCH_RST, HIGH);
        return false;
    }

    digitalWrite(PIN_TOUCH_RST, HIGH);

    const uint32_t startMs = millis();
    while (true) {
        Wire.beginTransmission(TOUCH_I2C_ADDR);
        if (Wire.endTransmission(true) == 0) {
            available_ = true;
            break;
        }
        if (millis() - startMs >= RESET_RECOVERY_MAX_MS) {
            break;
        }
        delay(RESET_POLL_STEP_MS);
    }
    return available_;
}

bool TouchFT6336::isAvailable() const {
    return available_;
}

bool TouchFT6336::hasAddressConflict() const {
    return addressConflict_;
}

uint32_t TouchFT6336::errorCount() const {
    return totalErrors_;
}

TouchStatus TouchFT6336::status() const {
    return TouchStatus{available_, addressConflict_, totalErrors_};
}

void TouchFT6336::recordReadError() {
    ++totalErrors_;
    ++consecutiveErrors_;
    if (consecutiveErrors_ >= MAX_CONSECUTIVE_ERRORS) {
        available_ = false;
    }
}

bool TouchFT6336::pollTap(uint32_t nowMs, TouchPoint& out) {
    out.pressed = false;
    if (!available_) {
        return false;
    }

    if (hasPolled_ && static_cast<int32_t>(nowMs - lastPollMs_) < POLL_INTERVAL_MS) {
        return false;
    }
    lastPollMs_ = nowMs;
    hasPolled_ = true;

    // Use STOP+START instead of repeated start for stability on shared ESP32-S3 I2C bus.
    Wire.beginTransmission(TOUCH_I2C_ADDR);
    Wire.write(REG_TD_STATUS);
    if (Wire.endTransmission(true) != 0) {
        wasPressed_ = false;
        recordReadError();
        return false;
    }

    const uint8_t received = Wire.requestFrom(TOUCH_I2C_ADDR, NUM_TOUCH_REGS);
    if (received != NUM_TOUCH_REGS) {
        while (Wire.available()) {
            Wire.read();
        }
        wasPressed_ = false;
        recordReadError();
        return false;
    }

    consecutiveErrors_ = 0;

    const uint8_t tdStatus = static_cast<uint8_t>(Wire.read());
    const uint8_t xh = static_cast<uint8_t>(Wire.read());
    const uint8_t xl = static_cast<uint8_t>(Wire.read());
    const uint8_t yh = static_cast<uint8_t>(Wire.read());
    const uint8_t yl = static_cast<uint8_t>(Wire.read());

    const uint8_t touches = tdStatus & 0x0F;
    if (touches == 0 || touches > 2) {
        wasPressed_ = false;
        return false;
    }

    const uint8_t eventFlag = (xh >> 6) & 0x03;
    if (eventFlag == EVENT_FLAG_LIFT_UP) {
        wasPressed_ = false;
        return false;
    }

    const bool risingEdge = !wasPressed_;
    wasPressed_ = true;
    if (!risingEdge) {
        return false;
    }

    if (hasTapped_ && static_cast<int32_t>(nowMs - lastTapMs_) < TAP_DEBOUNCE_MS) {
        return false;
    }
    lastTapMs_ = nowMs;
    hasTapped_ = true;

    const int16_t rawX = static_cast<int16_t>(((xh & 0x0F) << 8) | xl);
    const int16_t rawY = static_cast<int16_t>(((yh & 0x0F) << 8) | yl);

    int16_t mappedX = TOUCH_SWAP_XY ? rawY : rawX;
    int16_t mappedY = TOUCH_SWAP_XY ? rawX : rawY;

    if (TOUCH_INVERT_X) {
        mappedX = static_cast<int16_t>(SCREEN_WIDTH - 1) - mappedX;
    }
    if (TOUCH_INVERT_Y) {
        mappedY = static_cast<int16_t>(SCREEN_HEIGHT - 1) - mappedY;
    }

    out.x = clampCoord(mappedX, SCREEN_WIDTH);
    out.y = clampCoord(mappedY, SCREEN_HEIGHT);
    out.pressed = true;
    return true;
}
