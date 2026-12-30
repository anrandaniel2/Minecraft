#pragma once
#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <string_view>

namespace obsidian {

enum class LogLevel : uint8_t { Trace = 0, Debug, Info, Warn, Error };

class Logger {
public:
    using Sink = std::function<void(LogLevel, std::string_view)>;
    static Logger& instance();
    void set_sink(Sink sink) { sink_ = std::move(sink); }
    void set_min_level(LogLevel level) { min_level_ = level; }
    LogLevel min_level() const { return min_level_; }
    void write(LogLevel level, std::string_view message, const char* file, int line);
    uint64_t error_count() const { return error_count_; }

private:
    std::mutex mutex_;
    Sink sink_;
    LogLevel min_level_ = LogLevel::Info;
    uint64_t error_count_ = 0;
};

} // namespace obsidian

#define OBS_LOG(level, msg) \
    ::obsidian::Logger::instance().write(::obsidian::LogLevel::level, (msg), __FILE__, __LINE__)
#define LOG_TRACE(msg) OBS_LOG(Trace, msg)
#define LOG_DEBUG(msg) OBS_LOG(Debug, msg)
#define LOG_INFO(msg) OBS_LOG(Info, msg)
#define LOG_WARN(msg) OBS_LOG(Warn, msg)
#define LOG_ERROR(msg) OBS_LOG(Error, msg)
