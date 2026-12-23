#pragma once

#include <spdlog/logger.h>

#include <memory>
#include <utility>

namespace vvision {

// 全局异步日志
// 队列容量 8192 条，1 个后台线程，输出至 stderr。
// 所有日志级别共用队列，队列满时覆盖最旧的日志。
class Logger final {
    template<typename... Args>
    using Format = spdlog::format_string_t<Args...>;

public:
    // 日志级别
    enum class Level {
        Trace    = spdlog::level::trace,
        Debug    = spdlog::level::debug,
        Info     = spdlog::level::info,
        Warn     = spdlog::level::warn,
        Error    = spdlog::level::err,
        Critical = spdlog::level::critical,
        Off      = spdlog::level::off
    };

    // 主线程在启动工作线程前创建，只允许一个活跃实例。
    explicit Logger(Level level = Level::Info);

    // 所有工作线程退出后销毁，等待剩余日志输出完成。
    ~Logger() noexcept;

    Logger(const Logger&) = delete;
    Logger(Logger&&) = delete;
    Logger& operator=(const Logger&) = delete;
    Logger& operator=(Logger&&) = delete;

    // ================================================
    // 日志输出接口
    // 支持多线程并发调用，无活跃实例时忽略日志。
    // ================================================

    template<typename... Args>
    static void trace(Format<Args...> fmt, Args&&... args) noexcept
    {
        write(Level::Trace, fmt, std::forward<Args>(args)...);
    }

    template<typename... Args>
    static void debug(Format<Args...> fmt, Args&&... args) noexcept
    {
        write(Level::Debug, fmt, std::forward<Args>(args)...);
    }

    template<typename... Args>
    static void info(Format<Args...> fmt, Args&&... args) noexcept
    {
        write(Level::Info, fmt, std::forward<Args>(args)...);
    }

    template<typename... Args>
    static void warn(Format<Args...> fmt, Args&&... args) noexcept
    {
        write(Level::Warn, fmt, std::forward<Args>(args)...);
    }

    template<typename... Args>
    static void error(Format<Args...> fmt, Args&&... args) noexcept
    {
        write(Level::Error, fmt, std::forward<Args>(args)...);
    }

    template<typename... Args>
    static void critical(Format<Args...> fmt, Args&&... args) noexcept
    {
        write(Level::Critical, fmt, std::forward<Args>(args)...);
    }

private:
    // 统一日志写入入口
    template<typename... Args>
    static void write(Level level, Args&&... args) noexcept
    {
        if (!active_)
            return;

        try {
            active_->log(static_cast<spdlog::level::level_enum>(level),
                         std::forward<Args>(args)...);
        } catch (...) {
            reportFailure();
        }
    }

    // 日志系统自身异常，直接向 stderr 报告，禁止递归调用 Logger。
    static void reportFailure() noexcept;

private:
    // 异步输出资源
    struct AsyncOutput;
    std::unique_ptr<AsyncOutput> output_;

    // 借用 output_ 中的 logger，创建和销毁期间禁止并发写入。
    inline static spdlog::logger* active_{nullptr};
};

} // namespace vvision
