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

    // 成功和失败均由任务图结算，只派发本次登记的后继任务
    auto ids = item.ctx->finishTask(item.taskid, std::move(result));
    dispatchTasks(item.ctx, std::move(ids));
}

TaskIds
IScheduler::onTaskCancelled(const WorkItem& item)
{
    return item.ctx ? item.ctx->cancelTask(item.taskid) : TaskIds{};
}

bool
IScheduler::onContextAccepted(const std::shared_ptr<Context>& ctx)
{
    TaskIds ids;
    try {
        ids = ctx->initialize();
    } catch (...) {
        // 初始任务已由任务图回退，Context 负责唤醒输出线程
        std::clog << "[Scheduler] Context initialization failed: " << ctx->data().id << '\n';
        return false;
    }

    dispatchTasks(ctx, std::move(ids));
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
IScheduler::dispatchTasks(const std::shared_ptr<Context>& ctx, TaskIds ids)
{
    for (std::size_t i = 0; i < ids.size(); ++i) {
        const WorkItem item{ids[i], ctx};

        // 入队后任务可能立即被取走，先更新状态，提交失败时再取消
        if (!onTaskAccepted(item))
            continue;

        try {
            if (dispatchTask(item))
                continue;
        } catch (...) {
            std::clog << "[Scheduler] Task submission failed\n";
        }

        // 取消也可能产生后继任务，追加到本批末尾，避免递归派发
        const auto next = onTaskCancelled(item);
        ids.insert(ids.end(), next.begin(), next.end());
    }
}

} // namespace vvision
