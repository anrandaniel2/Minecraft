#include "log.hpp"

#include <chrono>
#include <cstdio>
#include <ctime>

namespace obsidian {

Logger& Logger::instance() {
    static Logger logger;
    return logger;
}

namespace {
const char* level_name(LogLevel level) {
    switch (level) {
        case LogLevel::Trace: return "TRACE";
        case LogLevel::Debug: return "DEBUG";
        case LogLevel::Info: return "INFO";
        case LogLevel::Warn: return "WARN";
        case LogLevel::Error: return "ERROR";
    }
    return "?";
}
} // namespace

void Logger::write(LogLevel level, std::string_view message, const char* file, int line) {
    if (level < min_level_) return;
    std::lock_guard<std::mutex> lock(mutex_);
    if (level == LogLevel::Error) ++error_count_;
    char stamp[32];
    std::time_t now = std::time(nullptr);
    std::tm tm{};
#if defined(_WIN32)
    localtime_s(&tm, &now);
#else
    localtime_r(&now, &tm);
#endif
    std::strftime(stamp, sizeof(stamp), "%H:%M:%S", &tm);
    std::string line_out = "[" + std::string(stamp) + "] [" + level_name(level) + "] " +
                           std::string(message) + "  (" + file + ":" + std::to_string(line) + ")";
    if (sink_) {
        sink_(level, line_out);
    } else {
        std::fprintf(stderr, "%s\n", line_out.c_str());
        std::fflush(stderr);
    }
}

} // namespace obsidian
