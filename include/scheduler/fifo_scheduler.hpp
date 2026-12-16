#pragma once

#include "scheduler.hpp"

#include <deque>
#include <mutex>
#include <unordered_map>

namespace vvision {

// 每种设备各自维护一个先进先出队列
class FIFOScheduler final : public IScheduler {
public:
    void submit(WorkItem item) override;
    std::optional<WorkItem> tryNext(DeviceType device) override;
    void onTaskFinished(const WorkItem&, double execution_ms) override;
    std::size_t pendingCount() const override;

    // 仅移除排队中的工作项，帧状态和任务图由调用方管理
    void cancelFrame(FrameId id) override;

private:
    mutable std::mutex mutex_;
    std::unordered_map<DeviceType, std::deque<WorkItem>> ready_queues_;
};

} // namespace vvision
