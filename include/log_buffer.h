#pragma once

#include <cstddef>
#include <cstdint>

enum class LogLevel : uint8_t {
    INFO,
    OK,
    WARN,
    ERR,
};

struct LogEntry {
    uint32_t timestampMs = 0;
    LogLevel level = LogLevel::INFO;
    char text[52] = {0};
};

class LogBuffer {
public:
    static constexpr size_t CAPACITY = 48;

    void add(LogLevel level, const char* fmt, ...) __attribute__((format(printf, 3, 4)));
    void clear();

    size_t count() const;
    bool getFromNewest(size_t indexFromNewest, LogEntry& out) const;
    uint32_t revision() const;

private:
    LogEntry entries_[CAPACITY] = {};
    size_t head_ = 0;
    size_t count_ = 0;
    uint32_t revision_ = 0;
};
