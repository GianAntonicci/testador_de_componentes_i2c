#pragma once

#include <cstdint>

// Shared I2C bus (external CN1 header + onboard touch/audio)
constexpr uint8_t PIN_I2C_SDA = 16;
constexpr uint8_t PIN_I2C_SCL = 15;
constexpr uint32_t I2C_CLOCK_HZ = 100000;
constexpr uint16_t I2C_TIMEOUT_MS = 50;

// Display (ILI9341 320x240 landscape via setRotation(1))
constexpr uint8_t PIN_TFT_BL = 45;
constexpr uint16_t SCREEN_WIDTH = 320;
constexpr uint16_t SCREEN_HEIGHT = 240;

// Capacitive touch (FT6336U on shared I2C bus)
constexpr uint8_t PIN_TOUCH_INT = 17;
constexpr uint8_t PIN_TOUCH_RST = 18;
constexpr uint8_t TOUCH_I2C_ADDR = 0x38;
constexpr bool TOUCH_SWAP_XY = true;
constexpr bool TOUCH_INVERT_X = false;
constexpr bool TOUCH_INVERT_Y = true;

// Onboard I2C addresses excluded from external device tests
constexpr uint8_t ONBOARD_I2C_ADDRS[] = {0x18, 0x38};
