#include "core/ischeduler.hpp"

#include <iostream>
#include <utility>
#include <exception>

namespace vvision {

IScheduler::IScheduler(
    BQueue<Frame>& data_queue,
    BQueue<std::shared_ptr<Context>>& context_queue,
    BQueue<WorkItem>& cpu_queue,
    BQueue<WorkItem>& npu_queue,
    BQueue<WorkItem>& gpu_queue)
    : data_queue_(data_queue),
      context_queue_(context_queue),
      cpu_queue_(cpu_queue),
      npu_queue_(npu_queue),
      gpu_queue_(gpu_queue) {}

void IScheduler::run()
{
    while (auto data = data_queue_.waitPop()) {
        std::shared_ptr<Context> ctx;
        try {
            ctx = std::make_shared<Context>(std::move(*data));
        } catch (...) {
            std::clog << "[Scheduler] Context setup failed; dropping input\n";
            continue;
        }
        dispatchContext(ctx);
    }
}

// =============================================================================================
// 事件回调函数
// =============================================================================================

bool
IScheduler::onTaskAccepted(const WorkItem& item)
{
    return updateTaskState(item, TaskState::Accepted);
}

bool
IScheduler::onTaskRunning(const WorkItem& item)
{
    return updateTaskState(item, TaskState::Running);
}

void
IScheduler::onTaskFinished(const WorkItem& item, Result result)
{
    if (result.success())
        onTaskCompleted(item, std::move(result));
    else
        onTaskFailed(item, std::move(result));
}

bool
IScheduler::onTaskCompleted(const WorkItem& item, Result result)
{
    if (!item.ctx || item.taskid >= item.ctx->amount())
        return false;

    auto& ctx = *item.ctx;
    std::vector<Task> successors;
    TaskId first;
    try {
        successors = transition(ctx.data(), ctx.getTask(item.taskid), result);
        if (!ctx.finishTask(item.taskid, std::move(result), successors, &first))
            return false;
    } catch (...) {
        return onTaskFailed(item, Result{EpOutput{}, std::current_exception()});
    }

    // 其他计算线程也可能追加任务，只派发本次登记的后继
    for (TaskId id = first; id < first + successors.size(); ++id)
        dispatchTask(WorkItem{id, item.ctx});

    return true;
}

bool
IScheduler::onTaskFailed(const WorkItem& item, Result result)
{
    return item.ctx && item.ctx->finishTask(item.taskid, std::move(result));
}

bool
IScheduler::onTaskCancelled(const WorkItem& item)
{
    return updateTaskState(item, TaskState::Cancelled);
}

bool
IScheduler::onContextAccepted(const std::shared_ptr<Context>& ctx)
{
    try {
        initialize(*ctx);
    } catch (...) {
        // 初始化失败时还没有任务入队，取消已登记的任务并唤醒输出线程
        const auto count = ctx->finishInitialization();
        for (TaskId id = 0; id < count; ++id)
            onTaskCancelled(WorkItem{id, ctx});

        std::clog << "[Scheduler] Context initialization failed: " << ctx->data().id << '\n';
        return false;
    }

    const auto count = ctx->finishInitialization();
    for (TaskId id = 0; id < count; ++id)
        dispatchTask(WorkItem{id, ctx});

    return true;
}

bool
IScheduler::onContextRejected(const std::shared_ptr<Context>& ctx)
{
    std::clog << "[Scheduler] Context rejected; dropping frame: " << ctx->data().id << '\n';
    return false;
}

// =============================================================================================
// 事件分发函数
// =============================================================================================

bool
IScheduler::dispatchContext(const std::shared_ptr<Context>& ctx)
{
    try {
        if (!context_queue_.tryPush(std::shared_ptr<Context>{ctx}))
            return onContextRejected(ctx);
    } catch (...) {
        return onContextRejected(ctx);
    }

    return onContextAccepted(ctx);
}

bool
IScheduler::dispatchTask(WorkItem&& item)
{
    // 入队后任务可能立即被取走，先更新状态，提交失败时再取消
    if (!onTaskAccepted(item))
        return false;

    try {
        const auto& task = item.ctx->getTask(item.taskid);
        switch (task.device) {
        case TaskDevice::CPU:
            if (cpu_queue_.tryPush(std::move(item)))
                return true;
            break;
        case TaskDevice::NPU:
            if (npu_queue_.tryPush(std::move(item)))
                return true;
            break;
        case TaskDevice::GPU:
            if (gpu_queue_.tryPush(std::move(item)))
                return true;
            break;
        }
    } catch (...) {
        std::clog << "[Scheduler] Task submission failed\n";
    }

    onTaskCancelled(item);
    return false;
}

// =============================================================================================
// 更新任务状态函数
// =============================================================================================

bool
IScheduler::updateTaskState(const WorkItem& item, TaskState state)
{
    return item.ctx && item.ctx->updateState(item.taskid, state);
}

} // namespace vvision
