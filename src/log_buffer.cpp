#include "log_buffer.h"

#include <Arduino.h>

#include <cstdarg>
#include <cstdio>

namespace {

const char* levelTag(LogLevel level) {
    switch (level) {
        case LogLevel::INFO:
            return "INFO";
        case LogLevel::OK:
            return "OK";
        case LogLevel::WARN:
            return "WARN";
        case LogLevel::ERR:
            return "ERR";
    }
    return "INFO";
}

}  // namespace

void LogBuffer::add(LogLevel level, const char* fmt, ...) {
    const uint32_t now = millis();
    const uint32_t totalSeconds = now / 1000UL;
    const uint32_t mins = (totalSeconds / 60UL) % 100UL;
    const uint32_t secs = totalSeconds % 60UL;

    LogEntry& entry = entries_[head_];
    entry.timestampMs = now;
    entry.level = level;

    const int prefixLen = std::snprintf(
        entry.text,
        sizeof(entry.text),
        "[%02lu:%02lu] ",
        static_cast<unsigned long>(mins),
        static_cast<unsigned long>(secs));

    if (prefixLen > 0 && static_cast<size_t>(prefixLen) < sizeof(entry.text)) {
        va_list args;
        va_start(args, fmt);
        std::vsnprintf(
            entry.text + prefixLen,
            sizeof(entry.text) - static_cast<size_t>(prefixLen),
            fmt,
            args);
        va_end(args);
    }

    entry.text[sizeof(entry.text) - 1] = '\0';

    head_ = (head_ + 1) % CAPACITY;
    if (count_ < CAPACITY) {
        ++count_;
    }
    ++revision_;

    Serial.printf("[%s] %s\n", levelTag(level), entry.text);
}

void LogBuffer::clear() {
    head_ = 0;
    count_ = 0;
    ++revision_;
}

size_t LogBuffer::count() const {
    return count_;
}

bool LogBuffer::getFromNewest(size_t indexFromNewest, LogEntry& out) const {
    if (indexFromNewest >= count_) {
        return false;
    }

    const size_t idx = (head_ + CAPACITY - 1 - indexFromNewest) % CAPACITY;
    out = entries_[idx];
    return true;
}

uint32_t LogBuffer::revision() const {
    return revision_;
}
