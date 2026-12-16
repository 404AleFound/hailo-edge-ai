#include "scheduler/fifo_scheduler.hpp"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace vvision {

void FIFOScheduler::submit(WorkItem item)
{
    if (!item.context) throw std::invalid_argument("Missing frame context");

    std::lock_guard<std::mutex> lock(mutex_);
    if (item.context->cancelled.load()) return;

    // 从任务图读取设备类型，避免在 WorkItem 中重复保存
    const auto task = item.context->task_graph.getTask(item.task_id);
    if (!task) throw std::invalid_argument("Unknown task ID");
    if (task->state != TaskState::Ready)
        throw std::logic_error("Task is not ready");

    auto& queue = ready_queues_[task->device];

    // 不同帧可以使用相同的任务编号，同一工作项只排队一次
    const auto duplicate = [&](const WorkItem& queued) {
        return queued.context->frame->id == item.context->frame->id &&
               queued.task_id == item.task_id;
    };
    if (std::none_of(queue.begin(), queue.end(), duplicate))
        queue.push_back(std::move(item));
}

std::optional<WorkItem> FIFOScheduler::tryNext(DeviceType device)
{
    std::lock_guard<std::mutex> lock(mutex_);
    auto it = ready_queues_.find(device);
    if (it == ready_queues_.end()) return std::nullopt;

    // 只取指定设备的队首，跳过排队期间被取消的任务
    auto& queue = it->second;
    while (!queue.empty()) {
        auto item = std::move(queue.front());
        queue.pop_front();
        if (item.context->cancelled.load()) continue;

        // 执行器接收后再调用 markRunning，拒绝时仍可重新提交
        const auto task = item.context->task_graph.getTask(item.task_id);
        if (task && task->state == TaskState::Ready) return item;
    }
    return std::nullopt;
}

void FIFOScheduler::onTaskFinished(const WorkItem&, double)
{
    // FIFO 的顺序不受历史执行耗时影响
}

std::size_t FIFOScheduler::pendingCount() const
{
    std::lock_guard<std::mutex> lock(mutex_);
    std::size_t count = 0;
    for (const auto& entry : ready_queues_) count += entry.second.size();
    return count;
}

void FIFOScheduler::cancelFrame(FrameId id)
{
    std::lock_guard<std::mutex> lock(mutex_);
    // 从所有设备队列移除该帧，保留其他帧的相对顺序
    for (auto& entry : ready_queues_) {
        auto& queue = entry.second;
        auto removed = std::remove_if(queue.begin(), queue.end(),
            [id](const WorkItem& item) { return item.context->frame->id == id; });
        queue.erase(removed, queue.end());
    }
}

} // namespace vvision
