// OBSIDIAN - Logging implementation.
#include "engine/logging/logger.h"
#include <cstdio>
#include <cstdarg>
#include <fstream>

namespace obsidian::log {

const char* level_name(Level l) {
    switch (l) {
        case Level::Trace: return "TRACE";
        case Level::Debug: return "DEBUG";
        case Level::Info:  return "INFO ";
        case Level::Warn:  return "WARN ";
        case Level::Error: return "ERROR";
        case Level::Fatal: return "FATAL";
    }
    return "?????";
}

// A tiny file sink (own std::ofstream, flushed on demand).
class Logger::FileSink {
public:
    std::ofstream out;
    explicit FileSink(const std::string& path) : out(path, std::ios::out | std::ios::app) {}
};

Logger::Logger() = default;
Logger::~Logger() { delete file_; }

Logger& Logger::instance() {
    static Logger inst;
    return inst;
}

void Logger::set_file_sink(const std::string& path) {
    std::lock_guard<std::mutex> g(mtx_);
    delete file_;
    file_ = new FileSink(path);
}

void Logger::flush() {
    std::lock_guard<std::mutex> g(mtx_);
    if (file_) file_->out.flush();
}

bool Logger::emit(Level l, std::string_view msg, const std::source_location& loc) {
    if (l < level_.load()) return false;
    const char* name = level_name(l);
    char timebuf[32];
    {
        std::time_t t = std::time(nullptr);
        std::tm tm{};
        localtime_r(&t, &tm);
        std::strftime(timebuf, sizeof(timebuf), "%H:%M:%S", &tm);
    }
    const char* file = loc.file_name();
    // Strip path to basename for compactness.
    const char* base = file;
    for (const char* p = file; *p; ++p) if (*p == '/' || *p == '\\') base = p + 1;

    char line[1024];
    std::snprintf(line, sizeof(line), "[%s][%s] %.*s (%s:%d)\n",
                  timebuf, name,
                  (int)msg.size(), msg.data(),
                  base, loc.line());

    {
        std::lock_guard<std::mutex> g(mtx_);
        std::fputs(line, stderr);
        if (file_) {
            file_->out << line;
        }
    }
    return true;
}

namespace detail {

std::string vformat(const char* fmt, std::va_list ap) {
    std::va_list ap2;
    va_copy(ap2, ap);
    int n = std::vsnprintf(nullptr, 0, fmt, ap2);
    va_end(ap2);
    if (n < 0) return {};
    std::string s;
    s.resize((size_t)n + 1);
    std::vsnprintf(s.data(), s.size(), fmt, ap);
    s.resize((size_t)n);
    return s;
}

std::string format(const char* fmt, ...) {
    std::va_list ap;
    va_start(ap, fmt);
    std::string s = vformat(fmt, ap);
    va_end(ap);
    return s;
}

} // namespace detail
} // namespace obsidian::log
