#pragma once

#include "core/bqueue.hpp"
#include "core/context.hpp"

#include <functional>

namespace vvision {

class IExecutor {
public:
    using FinishCallback = std::function<void(const WorkItem&, Result)>;

    IExecutor(TaskDevice device, BQueue<WorkItem>& queue, FinishCallback on_finish);
    virtual ~IExecutor() = default;
    IExecutor(const IExecutor&) = delete;
    IExecutor& operator=(const IExecutor&) = delete;

    // 单个计算线程调用，队列关闭且取空后退出。
    void run();

private:
    Result execute(const WorkItem& item);

    // 设备校验通过后调用，派生类只读输入帧和任务描述。
    virtual Result executeTask(const Frame& frame, const Task& task) = 0;

    const TaskDevice device_;
    BQueue<WorkItem>& queue_;
    FinishCallback on_finish_;
};

} // namespace vvision
