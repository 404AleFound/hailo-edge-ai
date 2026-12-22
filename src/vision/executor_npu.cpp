#include "vision/executor_npu.hpp"
#include "algorithm/mock.hpp"

#include <utility>

namespace vvision {

NPUExecutor::NPUExecutor(BQueue<WorkItem>& queue, FinishCallback on_finish)
    : IExecutor(TaskDevice::NPU, queue, std::move(on_finish)) {}

Result
NPUExecutor::executeTask(const Frame&, const Task& task)
{
    return executeMockTask(task);
}

} // namespace vvision
