#pragma once

#include "common/types.hpp"
#include "framework/task.hpp"
#include "io/sink.hpp"

#include <cstddef>
#include <functional>
#include <string>

namespace vvision {

class ConsoleSink final : public Sink {
public:
    struct Config {
        bool per_frame{true};
        bool per_task{false};
        // 可选的任务名称，未指定时按 TaskType 输出
        std::function<std::string(const Frame&, const Task&)> task_name;
    };

    struct Stats {
        std::size_t frames{};
        std::size_t completed{};
        std::size_t failed{};
        std::size_t cancelled{};
    };

    // total 由调用者持有，输出线程独占写入，在 waitAll() 返回后读取
    ConsoleSink(ContextQueue& queue, Config config, Stats& total);

private:
    void waitFinished(Context& ctx) override;
    void consume(const Context& ctx) override;
    std::string taskName(const Frame& frame, const Task& task) const;

    const Config config_;
    Stats& total_;
};

} // namespace vvision
