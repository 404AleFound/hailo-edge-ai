#include "scheduler/fifo_scheduler.hpp"
#include <algorithm>
#include <stdexcept>
#include <utility>

namespace vvision {

FIFOScheduler::FIFOScheduler()
{
    for (auto d : {DeviceType::CPU, DeviceType::NPU, DeviceType::GPU, DeviceType::Mock})
        ready_queues_.try_emplace(d);
}

void 
FIFOScheduler::submit(WorkItem item)
{
    if (!item.context) throw std::invalid_argument("Missing frame context");
    const auto task = item.context->task_graph.getTask(item.task_id);
    if (!task) throw std::invalid_argument("Unknown task ID");
    if (task->state != TaskState::Ready) throw std::logic_error("Task is not ready");

    auto& q = ready_queues_.at(task->device);
    {
        std::lock_guard<std::mutex> lock(q.mutex);
        if (q.closed) throw std::logic_error("Device queue closed");
        if (item.context->cancelled.load()) return;
        for (const auto& x : q.items)
            if (x.context->frame->id == item.context->frame->id && x.task_id == item.task_id)
                return;
        q.items.push_back(std::move(item));
    }
    q.not_empty.notify_one();
}

std::optional<WorkItem> 
FIFOScheduler::take(DeviceType device, bool wait)
{
    auto& q = ready_queues_.at(device);
    std::unique_lock<std::mutex> lock(q.mutex);
    for (;;) {
        if (wait) q.not_empty.wait(lock, [&]{ return q.closed || !q.items.empty(); });
        if (q.items.empty()) return std::nullopt;
        auto item = std::move(q.items.front());
        q.items.pop_front();
        auto task = item.context->task_graph.getTask(item.task_id);
        if (!item.context->cancelled.load() && task && task->state == TaskState::Ready) {
            // 阻塞领取和在途计数在同一把锁下完成，避免 waitIdle 提前返回。
            if (wait) ++q.active;
            if (q.items.empty() && !q.active) q.idle.notify_all();
            return item;
        }
        if (q.items.empty() && !q.active) q.idle.notify_all();
    }
}

std::optional<WorkItem> FIFOScheduler::tryNext(DeviceType d) { return take(d, false); }
std::optional<WorkItem> FIFOScheduler::waitNext(DeviceType d) { return take(d, true); }

void
FIFOScheduler::workerDone(DeviceType d)
{
    auto& q = ready_queues_.at(d);
    std::lock_guard<std::mutex> lock(q.mutex);
    if (!q.active) throw std::logic_error("Unmatched workerDone");
    if (--q.active == 0 && q.items.empty()) q.idle.notify_all();
}

void
FIFOScheduler::waitIdle(DeviceType d)
{
    auto& q = ready_queues_.at(d);
    std::unique_lock<std::mutex> lock(q.mutex);
    q.idle.wait(lock, [&]{ return !q.active && q.items.empty(); });
}

void FIFOScheduler::closeDevice(DeviceType d)
{
    auto& q = ready_queues_.at(d);
    {
        std::lock_guard<std::mutex> lock(q.mutex);
        q.closed = true;
    }
    q.not_empty.notify_all();
}

void FIFOScheduler::shutdown()
{
    for (auto& entry : ready_queues_) closeDevice(entry.first);
}

void FIFOScheduler::onTaskFinished(const WorkItem&, double)
{
    // FIFO 不根据历史执行耗时调整顺序。
}

std::size_t FIFOScheduler::pendingCount() const
{
    std::size_t count = 0;
    for (const auto& entry : ready_queues_) {
        std::lock_guard<std::mutex> lock(entry.second.mutex);
        count += entry.second.items.size();
    }
    return count;
}

void FIFOScheduler::cancelFrame(FrameId id)
{
    for (auto& entry : ready_queues_) {
        auto& q = entry.second;
        std::lock_guard<std::mutex> lock(q.mutex);
        q.items.erase(std::remove_if(q.items.begin(), q.items.end(),
            [id](const WorkItem& item){ return item.context->frame->id == id; }), q.items.end());
        if (q.items.empty() && !q.active) q.idle.notify_all();
    }
}

} // namespace vvision
