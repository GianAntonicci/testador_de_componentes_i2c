#pragma once

#include <cstdint>

// Dedicated external I2C test bus (Wire1 on free JST header: IO14/IO21)
constexpr uint8_t PIN_I2C_SDA = 14;
constexpr uint8_t PIN_I2C_SCL = 21;
constexpr uint32_t I2C_CLOCK_HZ = 100000;
constexpr uint16_t I2C_TIMEOUT_MS = 50;

// Display (ILI9341 320x240 landscape via setRotation(1))
constexpr uint8_t PIN_TFT_BL = 45;
constexpr uint16_t SCREEN_WIDTH = 320;
constexpr uint16_t SCREEN_HEIGHT = 240;

// Capacitive touch (FT6336U isolated on dedicated onboard Wire bus)
constexpr uint8_t PIN_TOUCH_SDA = 16;
constexpr uint8_t PIN_TOUCH_SCL = 15;
constexpr uint8_t PIN_TOUCH_INT = 17;
constexpr uint8_t PIN_TOUCH_RST = 18;
constexpr uint8_t TOUCH_I2C_ADDR = 0x38;
constexpr bool TOUCH_SWAP_XY = true;
constexpr bool TOUCH_INVERT_X = false;
constexpr bool TOUCH_INVERT_Y = true;
