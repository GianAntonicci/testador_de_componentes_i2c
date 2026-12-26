#include "testers/ads1115_tester.h"

#include <Arduino.h>
#include <Wire.h>

#include <cstdio>

namespace {

constexpr uint8_t REG_CONVERSION = 0x00;
constexpr uint8_t REG_CONFIG = 0x01;
constexpr float FSR_VOLTS = 4.096f;

uint16_t buildSingleShotConfig(uint8_t channel) {
    // OS=1 (start), MUX=100+ch (single-ended), PGA=001 (+/-4.096V), MODE=1 (single-shot), DR=100 (128 SPS), COMP_QUE=11 (off)
    const uint16_t mux = static_cast<uint16_t>((0x04 + (channel & 0x03)) << 12);
    return static_cast<uint16_t>(0x8000 | mux | 0x0200 | 0x0100 | 0x0080 | 0x0003);
}

}  // namespace

const char* Ads1115Tester::name() const {
    return "ADS1115";
}

bool Ads1115Tester::detect(const I2CScanResult& scan, uint8_t& outAddr) const {
    for (uint8_t i = 0; i < scan.totalCount; ++i) {
        const I2CDeviceInfo& dev = scan.devices[i];
        if (!dev.isOnboard && dev.kind == DeviceKind::ADS1115) {
            outAddr = dev.address;
            return true;
        }
    }
    return false;
}

bool Ads1115Tester::init(uint8_t addr, LogBuffer& log) {
    reset();
    addr_ = addr;

    float v0 = 0.0f;
    float v1 = 0.0f;
    if (!readChannelBlocking(0, v0) || !readChannelBlocking(1, v1)) {
        log.add(LogLevel::ERR, "ADS1115 leitura falhou @ 0x%02X", addr_);
        reset();
        return false;
    }

    volts_[0] = v0;
    volts_[1] = v1;
    hasReading_ = true;
    ready_ = true;
    lastUpdateMs_ = millis();

    log.add(LogLevel::OK, "ADS1115 OK @ 0x%02X: A0=%.2fV A1=%.2fV", addr_, volts_[0], volts_[1]);
    return true;
}

bool Ads1115Tester::update(uint32_t nowMs, LogBuffer& log) {
    (void)log;
    if (!ready_) {
        return false;
    }

    if (convPending_) {
        if (static_cast<int32_t>(nowMs - convStartMs_) < static_cast<int32_t>(CONV_WAIT_MS)) {
            return true;
        }
        convPending_ = false;
        float v = 0.0f;
        if (!readConversion(v)) {
            return false;
        }
        volts_[nextChannel_] = v;
        hasReading_ = true;
        nextChannel_ = (nextChannel_ == 0) ? 1 : 0;
        lastUpdateMs_ = nowMs;
        return true;
    }

    if (static_cast<int32_t>(nowMs - lastUpdateMs_) < static_cast<int32_t>(UPDATE_INTERVAL_MS)) {
        return true;
    }

    if (!startConversion(nextChannel_)) {
        return false;
    }
    convPending_ = true;
    convStartMs_ = nowMs;
    return true;
}

bool Ads1115Tester::manualTest(LogBuffer& log) {
    if (!ready_) {
        return false;
    }

    convPending_ = false;
    for (uint8_t ch = 0; ch < 4; ++ch) {
        if (!readChannelBlocking(ch, volts_[ch])) {
            log.add(LogLevel::ERR, "ADS1115 falha CH%u @ 0x%02X", ch, addr_);
            return false;
        }
    }

    hasReading_ = true;
    lastUpdateMs_ = millis();
    log.add(
        LogLevel::OK,
        "ADS: %.2f %.2f %.2f %.2fV",
        volts_[0],
        volts_[1],
        volts_[2],
        volts_[3]);
    return true;
}

void Ads1115Tester::reset() {
    addr_ = 0;
    ready_ = false;
    hasReading_ = false;
    convPending_ = false;
    nextChannel_ = 0;
    for (float& v : volts_) {
        v = 0.0f;
    }
    lastUpdateMs_ = 0;
    convStartMs_ = 0;
}

bool Ads1115Tester::isReady() const {
    return ready_;
}

void Ads1115Tester::formatSummary(char* buf, size_t len) const {
    if (buf == nullptr || len == 0) {
        return;
    }

    if (!ready_ || !hasReading_) {
        std::snprintf(buf, len, "Aguardando ADS1115 (0x48-4B)");
    } else {
        std::snprintf(buf, len, "A0: %.2fV   A1: %.2fV", volts_[0], volts_[1]);
    }
    buf[len - 1] = '\0';
}

bool Ads1115Tester::startConversion(uint8_t channel) const {
    const uint16_t cfg = buildSingleShotConfig(channel);
    Wire1.beginTransmission(addr_);
    Wire1.write(REG_CONFIG);
    Wire1.write(static_cast<uint8_t>(cfg >> 8));
    Wire1.write(static_cast<uint8_t>(cfg & 0xFF));
    return Wire1.endTransmission(true) == 0;
}

bool Ads1115Tester::readConversion(float& outVolts) const {
    Wire1.beginTransmission(addr_);
    Wire1.write(REG_CONVERSION);
    if (Wire1.endTransmission(true) != 0) {
        return false;
    }

    const uint8_t received = Wire1.requestFrom(addr_, static_cast<uint8_t>(2));
    if (received != 2) {
        while (Wire1.available()) {
            Wire1.read();
        }
        return false;
    }

    const uint8_t msb = static_cast<uint8_t>(Wire1.read());
    const uint8_t lsb = static_cast<uint8_t>(Wire1.read());
    const int16_t raw = static_cast<int16_t>((static_cast<uint16_t>(msb) << 8) | lsb);
    outVolts = (static_cast<float>(raw) * FSR_VOLTS) / 32768.0f;
    return true;
}

bool Ads1115Tester::readChannelBlocking(uint8_t channel, float& outVolts) const {
    if (!startConversion(channel)) {
        return false;
    }
    delay(CONV_WAIT_MS);
    return readConversion(outVolts);
}
