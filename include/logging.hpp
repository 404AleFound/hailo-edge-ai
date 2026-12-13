#pragma once

#include <atomic>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string_view>

namespace hailo_edge_ai::logging {

enum class LogLevel { Debug, Info, Warn, Error, Off };

class Logger {
public:
    static Logger& instance();
    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

    void setLevel(LogLevel minimum) { level_.store(minimum, std::memory_order_relaxed); }
    LogLevel level() const { return level_.load(std::memory_order_relaxed); }
    bool enabled(LogLevel severity) const {
        return severity != LogLevel::Off && severity >= level();
    }

    // Append to a file in addition to stderr. An empty path disables file output.
    bool setFile(const std::string& path);
    bool flush();
    void write(LogLevel severity, std::string_view message, std::string_view file = {},
               int line = 0, std::string_view function = {});

private:
    Logger() = default;
    std::atomic<LogLevel> level_{LogLevel::Info};
    std::mutex mutex_;
    std::ofstream file_;
};

class LogMessage {
public:
    LogMessage(LogLevel severity, const char* file, int line, const char* function = "")
        : severity_(severity), file_(file), line_(line), function_(function) {}
    ~LogMessage() noexcept;
    LogMessage(const LogMessage&) = delete;
    LogMessage& operator=(const LogMessage&) = delete;

    std::ostream& stream() { return stream_; }

private:
    LogLevel severity_;
    const char* file_;
    int line_;
    const char* function_;
    std::ostringstream stream_;
};

} // namespace hailo_edge_ai::logging

// A complete if/else keeps the caller's else paired and skips disabled operands.
#define HAILO_EDGE_LOG(severity)                                                      \
    if (!::hailo_edge_ai::logging::Logger::instance().enabled(                         \
            ::hailo_edge_ai::logging::LogLevel::severity)) {                          \
    } else                                                                            \
        ::hailo_edge_ai::logging::LogMessage(                                          \
            ::hailo_edge_ai::logging::LogLevel::severity, __FILE__, __LINE__, __func__) \
            .stream()

#define LOG_DEBUG HAILO_EDGE_LOG(Debug)
#define LOG_INFO HAILO_EDGE_LOG(Info)
#define LOG_WARN HAILO_EDGE_LOG(Warn)
#define LOG_ERROR HAILO_EDGE_LOG(Error)
