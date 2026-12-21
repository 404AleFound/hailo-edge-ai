#include "vision/scheduler_fifo.hpp"
#include "vision/graph_vehicle.hpp"

#include <utility>

namespace vvision {

FIFOScheduler::FIFOScheduler(
    BQueue<Frame>& data_queue,
    BQueue<std::shared_ptr<Context>>& context_queue,
    BQueue<WorkItem>& cpu_queue,
    BQueue<WorkItem>& npu_queue,
    BQueue<WorkItem>& gpu_queue,
    GraphFactory graph_factory)
    : IScheduler(data_queue, context_queue,
                 graph_factory ? std::move(graph_factory) : [] { return std::make_unique<VehicleGraph>(); }),
      cpu_queue_(cpu_queue),
      npu_queue_(npu_queue),
      gpu_queue_(gpu_queue) {}

// =============================================================================================
// 事件分发函数
// =============================================================================================

bool
FIFOScheduler::dispatchTask(WorkItem item)
{
    const auto& task = item.ctx->getTask(item.taskid);
    switch (task.device) {
    case TaskDevice::CPU:
        return cpu_queue_.tryPush(std::move(item));
    case TaskDevice::NPU:
        return npu_queue_.tryPush(std::move(item));
    case TaskDevice::GPU:
        return gpu_queue_.tryPush(std::move(item));
    }
    return false;
}

} // namespace vvision
