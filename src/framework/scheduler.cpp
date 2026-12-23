#include "framework/scheduler.hpp"
#include "framework/context.hpp"

#include <algorithm>
#include <iostream>
#include <memory>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <utility>

namespace vvision {

namespace {

// 不同帧的任务编号可以相同，必须同时校验上下文和图内编号。
bool
containsTask(const ActiveContexts& contexts, const WorkItem& item)
{
    return item.ctx && std::find(contexts.begin(), contexts.end(), item.ctx) != contexts.end() &&
           item.taskid < item.ctx->amount();
}

} // namespace

Scheduler::Scheduler(BQueue<Frame>& data_queue,
                     BQueue<std::shared_ptr<Context>>& context_queue,
                     BQueue<WorkItem>& cpu_queue,
                     BQueue<WorkItem>& npu_queue,
                     BQueue<WorkItem>& gpu_queue,
                     TaskCallbacksFactory callbacks_factory,
                     SchedulePolicy policy)
    : data_queue_(data_queue),
      context_queue_(context_queue),
      cpu_queue_(cpu_queue),
      npu_queue_(npu_queue),
      gpu_queue_(gpu_queue),
      callbacks_factory_(std::move(callbacks_factory)),
      policy_(std::move(policy))
{
    if (!callbacks_factory_ || !policy_)
        throw std::invalid_argument("Scheduler requires a task callbacks factory and a schedule policy");
}

// =============================================================================================
// 上下文登记
// =============================================================================================

void
Scheduler::run()
{
    while (auto frame = data_queue_.waitPop()) {
        std::shared_ptr<Context> ctx;
        try {
            auto callbacks = callbacks_factory_(*frame);
            ctx = std::make_shared<Context>(std::move(*frame), std::move(callbacks));
        } catch (...) {
            std::clog << "[Scheduler] Context setup failed; dropping input\n";
            continue;
        }
        dispatchContext(ctx);
    }
    // 输入排空后再扫描一次，后续由 Executor 回调继续派发，设备队列由 Pipeline 关闭。
    dispatchTasks();
}

void
Scheduler::dispatchContext(const std::shared_ptr<Context>& ctx)
{
    // 先分配链表节点，避免向 Sink 登记后因分配失败而遗漏该帧。
    ActiveContexts incoming;
    bool submitted = false;
    try {
        incoming.push_back(ctx);
        submitted = context_queue_.tryPush(std::shared_ptr<Context>{ctx});
    } catch (...) {
        std::clog << "[Scheduler] Context submission failed: " << ctx->data().id << '\n';
    }
    if (!submitted) {
        onContextRejected(ctx);
        return;
    }
    onContextAccepted(ctx);

    try {
        if (!onTaskInitialized(ctx) || ctx->finished())
            return;
    } catch (...) {
        // 初始化异常时由 Context 通知已经开始等待的 Sink。
        std::clog << "[Scheduler] Context initialization failed: " << ctx->data().id << '\n';
        return;
    }

    {
        std::lock_guard guard(mutex_);
        active_contexts_.splice(active_contexts_.end(), incoming);
    }
    dispatchTasks();
}

void
Scheduler::removeFinishedContexts()
{
    active_contexts_.remove_if([](const auto& ctx) { return ctx->finished(); });
}

// =============================================================================================
// 任务派发
// =============================================================================================

void
Scheduler::dispatchTasks()
{
    for (;;) {
        ActiveContexts contexts;
        {
            std::lock_guard guard(mutex_);
            removeFinishedContexts();
            if (active_contexts_.empty())
                return;

            // 只复制 shared_ptr。其他线程可同时登记或移除上下文，快照中的任务状态仍实时更新。
            contexts = active_contexts_;
        }

        // 回调可能为本轮已扫描过的设备派生任务，有进展时用最新的上下文列表再扫一轮。
        bool changed = false;
        for (auto device : {TaskDevice::CPU, TaskDevice::NPU, TaskDevice::GPU}) {
            if (dispatchTask(contexts, device))
                changed = true;
        }
        if (!changed)
            return;
    }
}

bool
Scheduler::dispatchTask(const ActiveContexts& contexts, TaskDevice device)
{
    std::optional<WorkItem> selected;
    try {
        selected = policy_(contexts, device);
    } catch (...) {
        std::clog << "[Scheduler] Schedule policy failed\n";
        return false;
    }
    if (!selected)
        return false;

    const auto& item = *selected;
    if (!containsTask(contexts, item) || item.ctx->getTask(item.taskid).device != device) {
        std::clog << "[Scheduler] Invalid task selected\n";
        return false;
    }

    // 策略选中的任务可能已被其他线程接受。只有在图内成功转换状态的线程才能提交或取消。
    if (item.ctx->getState(item.taskid) != TaskState::Pending)
        return false;
    // 竞争失败由接受成功的线程继续扫描。若接受回调抛异常，任务图已将任务结算为 Failed。
    if (!onTaskAccepted(item))
        return item.ctx->getState(item.taskid) == TaskState::Failed;

    try {
        if (queueFor(device).tryPush(WorkItem{item}))
            return true;
    } catch (...) {
        std::clog << "[Scheduler] Task submission failed\n";
    }

    // 队列满、关闭或提交异常均只取消一次。取消回调产生的后继由下一轮派发。
    onTaskCancelled(item);
    return true;
}

BQueue<WorkItem>&
Scheduler::queueFor(TaskDevice device)
{
    switch (device) {
    case TaskDevice::CPU:
        return cpu_queue_;
    case TaskDevice::NPU:
        return npu_queue_;
    case TaskDevice::GPU:
        return gpu_queue_;
    }
    throw std::invalid_argument("Unknown task device");
}

// =============================================================================================
// 任务生命周期回调
// =============================================================================================

bool
Scheduler::onTaskInitialized(const std::shared_ptr<Context>& ctx)
{
    return ctx->initializeTask();
}

bool
Scheduler::onTaskAccepted(const WorkItem& item)
{
    return item.ctx->acceptTask(item.taskid);
}

bool
Scheduler::onTaskCancelled(const WorkItem& item)
{
    return item.ctx->cancelTask(item.taskid);
}

bool
Scheduler::onTaskStarted(const WorkItem& item)
{
    {
        std::lock_guard guard(mutex_);
        if (!containsTask(active_contexts_, item))
            return false;
    }
    if (item.ctx->getState(item.taskid) != TaskState::Accepted)
        return false;

    // 开始回调可以派生任务，也可能抛出异常，由任务图直接结算为 Failed。
    const bool started = item.ctx->startTask(item.taskid);
    if (started || item.ctx->getState(item.taskid) == TaskState::Failed)
        dispatchTasks();
    return started;
}

void
Scheduler::onTaskFinished(const WorkItem& item, Result result)
{
    {
        std::lock_guard guard(mutex_);
        if (!containsTask(active_contexts_, item))
            return;
    }

    // 兼容只上报结束事件的 Executor。同一任务的并发或重复结算由任务图拒绝。
    const auto state = item.ctx->getState(item.taskid);
    if (state != TaskState::Accepted && state != TaskState::Running)
        return;

    const bool settled = result.success()
        ? item.ctx->completeTask(item.taskid, std::move(result))
        : item.ctx->failTask(item.taskid, std::move(result));
    if (settled || item.ctx->getState(item.taskid) == TaskState::Failed)
        dispatchTasks();
}

} // namespace vvision
