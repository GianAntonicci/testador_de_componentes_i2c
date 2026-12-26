#pragma once

#include <cstddef>
#include <cstdint>

#include "i2c_bus.h"
#include "log_buffer.h"

class DeviceTester {
public:
    virtual ~DeviceTester() = default;

    virtual const char* name() const = 0;
    virtual bool detect(const I2CScanResult& scan, uint8_t& outAddr) const = 0;
    virtual bool init(uint8_t addr, LogBuffer& log) = 0;
    virtual bool update(uint32_t nowMs, LogBuffer& log) = 0;
    virtual bool manualTest(LogBuffer& log) = 0;
    virtual void reset() = 0;
    virtual bool isReady() const = 0;
    virtual void formatSummary(char* buf, size_t len) const = 0;
};
