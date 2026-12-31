#pragma once
#include <string>
#include <string_view>
#include <functional>
#include <mutex>

namespace obsidian {
enum class LogLevel { Debug = 0, Info = 1, Warn = 2, Error = 3 };

class Log {
public:
    static void setLevel(LogLevel l);
    static void setSink(std::function<void(LogLevel, std::string_view)> sink);
    static void write(LogLevel level, std::string_view msg);
    static void debug(std::string_view msg) { write(LogLevel::Debug, msg); }
    static void info(std::string_view msg) { write(LogLevel::Info, msg); }
    static void warn(std::string_view msg) { write(LogLevel::Warn, msg); }
    static void error(std::string_view msg) { write(LogLevel::Error, msg); }
private:
    static LogLevel level_;
    static std::function<void(LogLevel, std::string_view)> sink_;
    static std::mutex mu_;
};
} // namespace obsidian
