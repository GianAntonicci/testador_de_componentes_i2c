#include <Arduino.h>

#include "board_config.h"

namespace {

constexpr uint32_t SERIAL_BAUD = 115200;
constexpr uint32_t HEARTBEAT_INTERVAL_MS = 5000;
uint32_t lastHeartbeatMs = 0;

}  // namespace

void setup() {
    pinMode(PIN_TFT_BL, OUTPUT);
    digitalWrite(PIN_TFT_BL, HIGH);

    Serial.begin(SERIAL_BAUD);
    lastHeartbeatMs = millis();
    Serial.println("[BOOT] CYD ESP32-S3 I2C Tester ready");
}

void loop() {
    const uint32_t now = millis();
    if (now - lastHeartbeatMs >= HEARTBEAT_INTERVAL_MS) {
        lastHeartbeatMs = now;
    }
}
