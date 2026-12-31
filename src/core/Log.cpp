#include "core/Log.h"
#include <cstdio>
#include <chrono>

namespace obsidian {
LogLevel Log::level_ = LogLevel::Info;
std::function<void(LogLevel, std::string_view)> Log::sink_;
std::mutex Log::mu_;

void Log::setLevel(LogLevel l) { std::lock_guard g(mu_); level_ = l; }
void Log::setSink(std::function<void(LogLevel, std::string_view)> sink) {
    std::lock_guard g(mu_); sink_ = std::move(sink);
}
void Log::write(LogLevel level, std::string_view msg) {
    {
        std::lock_guard g(mu_);
        if (level < level_) return;
        if (sink_) { sink_(level, msg); return; }
    }
    const char* tag = level == LogLevel::Debug ? "DEBUG" : level == LogLevel::Info ? "INFO " :
                      level == LogLevel::Warn ? "WARN " : "ERROR";
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count();
    std::fprintf(stderr, "[%8lld] [%s] %.*s\n", (long long)ms, tag, (int)msg.size(), msg.data());
}
} // namespace obsidian
