#pragma once

#include "core/bqueue.hpp"
#include "core/context.hpp"

#include <functional>

namespace vvision {

class IExecutor {
public:
    using FinishCallback = std::function<void(const WorkItem&, Result)>;

    IExecutor(BQueue<WorkItem>& queue, FinishCallback on_finish);
    virtual ~IExecutor() = default;
    IExecutor(const IExecutor&) = delete;
    IExecutor& operator=(const IExecutor&) = delete;

    // 单个计算线程调用，队列关闭且取空后退出。
    void run();

private:
    Result execute(const WorkItem& item);
    // 任务编号由 WorkItem 提供，任务状态由 Scheduler 更新。
    virtual Result executeTask(const WorkItem& item) = 0;

    BQueue<WorkItem>& queue_;
    FinishCallback on_finish_;
};

} // namespace vvision
