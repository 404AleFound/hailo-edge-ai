#include "common/logger.hpp"

#include <spdlog/async_logger.h>
#include <spdlog/details/thread_pool.h>
#include <spdlog/sinks/stdout_sinks.h>

#include <cstdio>
#include <memory>
#include <stdexcept>
#include <string>

namespace vvision {

struct Logger::AsyncOutput {
    // async_logger 只持有线程池的弱引用，专用线程池由这里管理。
    std::shared_ptr<spdlog::details::thread_pool> pool;
    std::shared_ptr<spdlog::async_logger>         logger;

    explicit AsyncOutput(Level level)
        : pool(std::make_shared<spdlog::details::thread_pool>(8192, 1)),
          logger(std::make_shared<spdlog::async_logger>(
              "vvision", std::make_shared<spdlog::sinks::stderr_sink_mt>(), pool,
              spdlog::async_overflow_policy::overrun_oldest))
    {
        logger->set_level(static_cast<spdlog::level::level_enum>(level));
        logger->set_error_handler([](const std::string&) noexcept {
            Logger::reportFailure();
        });
    }

    ~AsyncOutput() noexcept
    {
        // 线程池析构时排空队列并等待后台线程退出，避免异步 flush 挤掉最旧的日志。
        pool.reset();
        std::fflush(stderr);
    }
};

Logger::Logger(Level level)
{
    if (active_)
        throw std::logic_error("Logger is already active");

    output_ = std::make_unique<AsyncOutput>(level);
    active_ = output_->logger.get();
}

Logger::~Logger() noexcept
{
    active_ = nullptr;
}

void
Logger::reportFailure() noexcept
{
    std::fputs("[Logger] Failed to write log message\n", stderr);
}

} // namespace vvision
