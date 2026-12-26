#pragma once

#include <cstddef>
#include <cstdint>

#include "device_tester.h"
#include "i2c_bus.h"
#include "log_buffer.h"
#include "ui_manager.h"

class TestManager {
public:
    static constexpr uint8_t kDisconnectThreshold = 3;
    static constexpr size_t MAX_TESTERS = 16;

    bool registerTester(DeviceTester* tester);
    void onScanResult(const I2CScanResult& scan, LogBuffer& log);
    void update(uint32_t nowMs, LogBuffer& log);
    uint8_t runManualTests(LogBuffer& log);
    size_t collectCards(TestCardInfo* outCards, size_t maxCards) const;
    uint8_t activeCount() const;

private:
    struct Slot {
        DeviceTester* tester = nullptr;
        uint8_t activeAddr = 0;
        uint8_t missCount = 0;
    };

    static bool isBusShorted(BusHealth health);
    void initSlot(Slot& slot, uint8_t addr, LogBuffer& log);
    void recordFailure(Slot& slot, LogBuffer& log, const char* reason);

    Slot slots_[MAX_TESTERS] = {};
    size_t count_ = 0;
    bool busShorted_ = false;
};
