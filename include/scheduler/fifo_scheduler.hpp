#pragma once

#include "scheduler.hpp"

#include <condition_variable>
#include <deque>
#include <mutex>
#include <unordered_map>

namespace vvision {

// 每种设备各自维护一个先进先出队列
class FIFOScheduler final : public IScheduler {
public:
    FIFOScheduler();

    void submit(WorkItem item) override;

    std::optional<WorkItem> waitNext(DeviceType device) override;

    std::optional<WorkItem> tryNext(DeviceType device) override;
    
    void workerDone(DeviceType device) override;

    void waitIdle(DeviceType device) override;

    void closeDevice(DeviceType device) override;

    void shutdown() override;

    void onTaskFinished(const WorkItem&, double execution_ms) override;

    std::size_t pendingCount() const override;

    // 仅移除排队中的工作项，帧状态和任务图由调用方管理
    void cancelFrame(FrameId id) override;

private:
    struct DeviceQueue {
        std::deque<WorkItem> items;
        mutable std::mutex mutex;
        std::condition_variable not_empty, idle;
        std::size_t active = 0;
        bool closed = false;
    };

    // take 函数，从对应的设备队列中取出任务
    std::optional<WorkItem> take(DeviceType device, bool wait);

    // 容器数组，准备队列
    std::unordered_map<DeviceType, DeviceQueue> ready_queues_;
};

} // namespace vvision
