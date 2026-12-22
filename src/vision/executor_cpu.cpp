#include "vision/executor_cpu.hpp"
#include "algorithm/mock.hpp"

#include <utility>

namespace vvision {

CPUExecutor::CPUExecutor(BQueue<WorkItem>& queue, FinishCallback on_finish)
    : IExecutor(TaskDevice::CPU, queue, std::move(on_finish)) {}

Result
CPUExecutor::executeTask(const Frame&, const Task& task)
{
    return executeMockTask(task);
}

} // namespace vvision
