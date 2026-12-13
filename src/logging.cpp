#include "logging.hpp"

#include <chrono>
#include <cstdio>
#include <ctime>
#include <iomanip>
#include <thread>

namespace hailo_edge_ai::logging {

static const char* label(LogLevel severity) {
    switch (severity) {
    case LogLevel::Debug: return "DEBUG";
    case LogLevel::Info: return "INFO";
    case LogLevel::Warn: return "WARN";
    case LogLevel::Error: return "ERROR";
    case LogLevel::Off: return "OFF";
    }
    return "UNKNOWN";
}

Logger& Logger::instance() {
    static Logger logger;
    return logger;
}

bool Logger::setFile(const std::string& path) {
    std::ofstream next;
    if (!path.empty()) {
        next.open(path, std::ios::app);
        if (!next)
            return false;
    }
    std::lock_guard<std::mutex> lock(mutex_);
    file_.swap(next);
    if (next.is_open())
        next.close();
    return !next.fail();
}

bool Logger::flush() {
    std::lock_guard<std::mutex> lock(mutex_);
    if (file_.is_open())
        file_.flush();
    return std::fflush(stderr) == 0 && !file_.fail();
}

void Logger::write(LogLevel severity, std::string_view message, std::string_view file,
                   int line, std::string_view function) {
    if (!enabled(severity))
        return;

    using namespace std::chrono;
    const auto now = system_clock::now();
    const auto whole = floor<seconds>(now);
    const auto time = system_clock::to_time_t(whole);
    std::tm local{};
    localtime_r(&time, &local);

    std::ostringstream out;
    out << std::put_time(&local, "%Y-%m-%d %H:%M:%S") << '.'
        << std::setfill('0') << std::setw(3) << duration_cast<milliseconds>(now - whole).count()
        << " [" << label(severity) << "] [" << std::this_thread::get_id() << "] ";
    if (!file.empty())
        out << file.substr(file.find_last_of("/\\") + 1) << ':' << line << ' ';
    if (!function.empty())
        out << function << ' ';
    out << message;
    if (message.empty() || message.back() != '\n')
        out << '\n';
    const auto record = out.str();

    std::lock_guard<std::mutex> lock(mutex_);
    std::fwrite(record.data(), 1, record.size(), stderr);
    if (file_.is_open()) {
        file_ << record;
        if (severity == LogLevel::Error)
            file_.flush();
    }
}

LogMessage::~LogMessage() noexcept {
    try {
        Logger::instance().write(severity_, stream_.str(), file_, line_, function_);
    } catch (...) {
        std::fputs("Failed to format log record\n", stderr);
    }
}

} // namespace hailo_edge_ai::logging
