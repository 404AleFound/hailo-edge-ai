#pragma once

#include "core/ischeduler.hpp"

namespace vvision {

class FIFOScheduler final : public IScheduler {
public:
    // 队列由 Pipeline 持有；没有对应 Executor 的设备队列须在启动前关闭。
    FIFOScheduler(BQueue<Frame>& data_queue,
                  BQueue<std::shared_ptr<Context>>& context_queue,
                  BQueue<WorkItem>& cpu_queue,
                  BQueue<WorkItem>& npu_queue,
                  BQueue<WorkItem>& gpu_queue,
                  GraphFactory graph_factory = {});

private:
    WorkItem selectTask(const ActiveContexts& contexts, TaskDevice device) const override;
    bool dispatchTask(WorkItem item) override;

    BQueue<WorkItem>& cpu_queue_;
    BQueue<WorkItem>& npu_queue_;
    BQueue<WorkItem>& gpu_queue_;
};

} // namespace vvision
