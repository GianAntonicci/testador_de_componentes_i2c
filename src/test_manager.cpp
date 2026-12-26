#include "test_manager.h"

#include <cstdio>

bool TestManager::isBusShorted(BusHealth health) {
    return health == BusHealth::SHORT_SDA ||
           health == BusHealth::SHORT_SCL ||
           health == BusHealth::SHORT_BOTH;
}

bool TestManager::registerTester(DeviceTester* tester) {
    if (tester == nullptr || count_ >= MAX_TESTERS) {
        return false;
    }

    for (size_t i = 0; i < count_; ++i) {
        if (slots_[i].tester == tester) {
            return false;
        }
    }

    slots_[count_++] = Slot{tester, 0, 0};
    return true;
}

void TestManager::initSlot(Slot& slot, uint8_t addr, LogBuffer& log) {
    if (slot.tester->init(addr, log)) {
        slot.activeAddr = addr;
        slot.missCount = 0;
    } else {
        slot.activeAddr = 0;
        slot.missCount = 0;
    }
}

void TestManager::recordFailure(Slot& slot, LogBuffer& log, const char* reason) {
    if (!slot.tester->isReady()) {
        slot.activeAddr = 0;
        slot.missCount = 0;
        return;
    }

    ++slot.missCount;
    if (slot.missCount >= kDisconnectThreshold) {
        log.add(
            LogLevel::WARN,
            "%s %s (0x%02X)",
            slot.tester->name(),
            reason,
            slot.activeAddr);
        slot.tester->reset();
        slot.activeAddr = 0;
        slot.missCount = 0;
    }
}

void TestManager::onScanResult(const I2CScanResult& scan, LogBuffer& log) {
    busShorted_ = isBusShorted(scan.health);
    if (busShorted_) {
        for (size_t i = 0; i < count_; ++i) {
            if (slots_[i].tester != nullptr && slots_[i].tester->isReady()) {
                recordFailure(slots_[i], log, "desconectado (curto)");
            }
        }
        return;
    }

    for (size_t i = 0; i < count_; ++i) {
        Slot& slot = slots_[i];
        if (slot.tester == nullptr) {
            continue;
        }

        uint8_t detectedAddr = 0;
        const bool found = slot.tester->detect(scan, detectedAddr);

        if (found) {
            if (!slot.tester->isReady()) {
                initSlot(slot, detectedAddr, log);
            } else if (detectedAddr != slot.activeAddr) {
                log.add(
                    LogLevel::WARN,
                    "%s mudou 0x%02X -> 0x%02X",
                    slot.tester->name(),
                    slot.activeAddr,
                    detectedAddr);
                slot.tester->reset();
                slot.activeAddr = 0;
                slot.missCount = 0;
                initSlot(slot, detectedAddr, log);
            } else {
                slot.missCount = 0;
            }
        } else if (slot.tester->isReady()) {
            recordFailure(slot, log, "desconectado");
        } else {
            slot.activeAddr = 0;
            slot.missCount = 0;
        }
    }
}

void TestManager::update(uint32_t nowMs, LogBuffer& log) {
    if (busShorted_) {
        return;
    }

    for (size_t i = 0; i < count_; ++i) {
        Slot& slot = slots_[i];
        if (slot.tester == nullptr || !slot.tester->isReady()) {
            continue;
        }

        if (slot.tester->update(nowMs, log)) {
            slot.missCount = 0;
        } else {
            recordFailure(slot, log, "sem resposta I2C");
        }
    }
}

uint8_t TestManager::runManualTests(LogBuffer& log) {
    if (busShorted_) {
        log.add(LogLevel::ERR, "Teste bloqueado: curto I2C");
        return 0;
    }

    uint8_t passed = 0;
    for (size_t i = 0; i < count_; ++i) {
        Slot& slot = slots_[i];
        if (slot.tester == nullptr || !slot.tester->isReady()) {
            continue;
        }

        if (slot.tester->manualTest(log)) {
            slot.missCount = 0;
            ++passed;
        } else {
            recordFailure(slot, log, "falhou no teste");
        }
    }
    return passed;
}

size_t TestManager::collectCards(TestCardInfo* outCards, size_t maxCards) const {
    if (outCards == nullptr || maxCards == 0) {
        return 0;
    }

    size_t written = 0;
    for (size_t i = 0; i < count_ && written < maxCards; ++i) {
        const Slot& slot = slots_[i];
        if (slot.tester == nullptr) {
            continue;
        }

        TestCardInfo& card = outCards[written++];
        card.ready = slot.tester->isReady();

        if (card.ready) {
            std::snprintf(
                card.title,
                sizeof(card.title),
                "%s @ 0x%02X",
                slot.tester->name(),
                slot.activeAddr);
        } else {
            std::snprintf(card.title, sizeof(card.title), "%s", slot.tester->name());
        }
        card.title[sizeof(card.title) - 1] = '\0';

        card.detail[0] = '\0';
        slot.tester->formatSummary(card.detail, sizeof(card.detail));
        if (card.detail[0] == '\0') {
            std::snprintf(
                card.detail,
                sizeof(card.detail),
                "%s",
                card.ready ? "Pronto" : "Aguardando conexao");
        }
        card.detail[sizeof(card.detail) - 1] = '\0';
    }

    return written;
}

uint8_t TestManager::activeCount() const {
    uint8_t active = 0;
    for (size_t i = 0; i < count_; ++i) {
        if (slots_[i].tester != nullptr && slots_[i].tester->isReady()) {
            ++active;
        }
    }
    return active;
}
