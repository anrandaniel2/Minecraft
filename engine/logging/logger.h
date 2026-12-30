// =============================================================================
// OBSIDIAN - Logging subsystem
// -----------------------------------------------------------------------------
// Leveled, thread-safe logger with a console sink. Designed to be the single
// front-door for diagnostic output across engine, world, networking and UI.
// No third-party dependency.
// =============================================================================
#pragma once

#include <string>
#include <string_view>
#include <atomic>
#include <mutex>
#include <source_location>
#include <cstdarg>

namespace obsidian::log {

enum class Level : int {
    Trace = 0,
    Debug = 1,
    Info = 2,
    Warn = 3,
    Error = 4,
    Fatal = 5,
};

const char* level_name(Level l);

class Logger {
public:
    static Logger& instance();

    void set_level(Level l) { level_.store(l); }
    Level level() const { return level_.load(); }

    // Core emit. Returns false if the message was below the threshold.
    bool emit(Level l, std::string_view msg,
              const std::source_location& loc = std::source_location::current());

    // Optionally route to a file sink as well as stderr.
    void set_file_sink(const std::string& path);

    // Flush any file sink.
    void flush();

private:
    Logger();
    ~Logger();
    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

    std::atomic<Level> level_{Level::Info};
    std::mutex mtx_;
    class FileSink;
    FileSink* file_ = nullptr;
};

} // namespace obsidian::log

// Convenience macros -----------------------------------------------------------
#define OBS_LOG_TRACE(...) ::obsidian::log::Logger::instance().emit(::obsidian::log::Level::Trace, ::obsidian::log::detail::format(__VA_ARGS__))
#define OBS_LOG_DEBUG(...) ::obsidian::log::Logger::instance().emit(::obsidian::log::Level::Debug, ::obsidian::log::detail::format(__VA_ARGS__))
#define OBS_LOG_INFO(...)  ::obsidian::log::Logger::instance().emit(::obsidian::log::Level::Info,  ::obsidian::log::detail::format(__VA_ARGS__))
#define OBS_LOG_WARN(...)  ::obsidian::log::Logger::instance().emit(::obsidian::log::Level::Warn,  ::obsidian::log::detail::format(__VA_ARGS__))
#define OBS_LOG_ERROR(...) ::obsidian::log::Logger::instance().emit(::obsidian::log::Level::Error, ::obsidian::log::detail::format(__VA_ARGS__))
#define OBS_LOG_FATAL(...) ::obsidian::log::Logger::instance().emit(::obsidian::log::Level::Fatal, ::obsidian::log::detail::format(__VA_ARGS__))

namespace obsidian::log::detail {
    std::string format(const char* fmt, ...);
    std::string vformat(const char* fmt, ::std::va_list ap);
}
