#include "vision/executor_gpu.hpp"
#include "algorithm/mock.hpp"

#include <utility>

namespace vvision {

GPUExecutor::GPUExecutor(BQueue<WorkItem>& queue, FinishCallback on_finish)
    : IExecutor(TaskDevice::GPU, queue, std::move(on_finish)) {}

Result
GPUExecutor::executeTask(const Frame&, const Task& task)
{
    return executeMockTask(task);
}

} // namespace vvision
