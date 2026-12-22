#include "vision/executor_cpu.hpp"
#include "algorithm/mock.hpp"

#include <utility>

namespace vvision {

CPUExecutor::CPUExecutor(BQueue<WorkItem>& queue, FinishCallback on_finish)
    : CPUExecutor(queue, std::move(on_finish), Config{std::make_unique<MockAlgorithm>()}) {}

CPUExecutor::CPUExecutor(BQueue<WorkItem>& queue, FinishCallback on_finish, Config config)
    : IExecutor(TaskDevice::CPU, queue, std::move(on_finish), std::move(config)) {}

} // namespace vvision
