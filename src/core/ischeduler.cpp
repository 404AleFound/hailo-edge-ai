#include "core/ischeduler.hpp"

#include <iostream>
#include <stdexcept>
#include <utility>

namespace vvision {

IScheduler::IScheduler(
    BQueue<Frame>& data_queue,
    BQueue<std::shared_ptr<Context>>& context_queue,
    GraphFactory graph_factory)
    : data_queue_(data_queue),
      context_queue_(context_queue),
      graph_factory_(std::move(graph_factory))
{
    if (!graph_factory_)
        throw std::invalid_argument("Scheduler requires a graph factory");
}

void IScheduler::run()
{
    while (auto data = data_queue_.waitPop()) {
        std::shared_ptr<Context> ctx;
        try {
            ctx = std::make_shared<Context>(std::move(*data), graph_factory_());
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
    return item.ctx && item.ctx->acceptTask(item.taskid);
}

bool
IScheduler::onTaskRunning(const WorkItem& item)
{
    return item.ctx && item.ctx->startTask(item.taskid);
}

void
IScheduler::onTaskFinished(const WorkItem& item, Result result)
{
    if (!item.ctx)
        return;

    std::unique_lock lock(mutex_);
    for (auto& device : devices_) {
        if (device.settling || device.item.ctx != item.ctx || device.item.taskid != item.taskid)
            continue;

        // 成功和失败均由任务图结算。业务钩子不持调度锁，登记后继前仍占用设备。
        device.settling = true;
        lock.unlock();
        item.ctx->finishTask(item.taskid, std::move(result));
        lock.lock();
        releaseDevice(device);
        dispatchTasks(lock);
        return;
    }
}

TaskIds
IScheduler::onTaskCancelled(const WorkItem& item)
{
    return item.ctx ? item.ctx->cancelTask(item.taskid) : TaskIds{};
}

bool
IScheduler::onContextAccepted(const std::shared_ptr<Context>& ctx)
{
    try {
        if (ctx->initialize().empty())
            return true;
    } catch (...) {
        // 初始任务已由任务图回退，Context 负责唤醒输出线程
        std::clog << "[Scheduler] Context initialization failed: " << ctx->data().id << '\n';
        return false;
    }

    std::unique_lock lock(mutex_);
    active_contexts_.push_back(ctx);
    dispatchTasks(lock);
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

void
IScheduler::dispatchTasks(std::unique_lock<std::mutex>& lock)
{
    // 登记、释放名额和选取 Pending 任务共用一把锁，不依赖设备队列是否为空。
    for (;;) {
        Device* rejected[3];
        std::size_t count = 0;
        for (auto& device : devices_) {
            if (device.item.ctx)
                continue;

            auto item = selectTask(active_contexts_, device.type);
            // 入队后任务可能立即被取走，先更新状态，提交失败时再取消
            if (!item.ctx || !onTaskAccepted(item))
                continue;
            device.item = item;
            try {
                if (dispatchTask(item))
                    continue;
            } catch (...) {
                std::clog << "[Scheduler] Task submission failed\n";
            }

            device.settling = true;
            rejected[count++] = &device;
        }
        if (count == 0)
            return;

        // 先提交其他空闲设备，再在锁外取消。补偿任务由下一轮选取，避免递归派发。
        for (std::size_t i = 0; i < count; ++i) {
            auto& device = *rejected[i];
            lock.unlock();
            onTaskCancelled(device.item);
            lock.lock();
            releaseDevice(device);
        }
    }
}

void
IScheduler::releaseDevice(Device& device)
{
    if (device.item.ctx->finished())
        active_contexts_.remove(device.item.ctx);
    device.item = {};
    device.settling = false;
}

} // namespace vvision
