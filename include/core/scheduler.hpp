#pragma once

#include "core/bqueue.hpp"
#include "core/context.hpp"
#include "core/types.hpp"

#include <functional>
#include <memory>

namespace vvision {

// 调度器负责上下文管理、设备资源管理及任务派发，外部定义任务选择策略。
class Scheduler final {
public:
    // 上下文创建函数，根据输入帧创建独立的上下文。
    using ContextFactory = std::function<std::shared_ptr<Context>(Frame)>;

    // 构造系列函数，遵循五法则，所有队列均由 Pipeline 持有。
    Scheduler(BQueue<Frame>& data_queue,
              BQueue<std::shared_ptr<Context>>& context_queue,
              BQueue<WorkItem>& cpu_queue,
              BQueue<WorkItem>& npu_queue,
              BQueue<WorkItem>& gpu_queue,
              ContextFactory context_factory,
              SchedulePolicy policy);

    ~Scheduler();
    Scheduler(const Scheduler&) = delete;
    Scheduler(Scheduler&&) = delete;
    Scheduler& operator=(const Scheduler&) = delete;
    Scheduler& operator=(Scheduler&&) = delete;

    // 调度器生命周期管理
    void    run();                                      // 由 Pipeline 启动调度线程

    // 任务执行事件回调
    bool    onTaskStarted(const WorkItem&);              // 开始执行任务，由 Executor 回调
    void    onTaskFinished(const WorkItem&, Result);     // 任务执行结束，由 Executor 回调

private:
    // 具体的内部实现
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace vvision
