#include "vision/executor_gpu.hpp"
#include "algorithm/mock.hpp"

#include <utility>

namespace vvision {

GPUExecutor::GPUExecutor(BQueue<WorkItem>& queue, FinishCallback on_finish)
    : GPUExecutor(queue, std::move(on_finish), Config{std::make_unique<MockAlgorithm>()}) {}

GPUExecutor::GPUExecutor(BQueue<WorkItem>& queue, FinishCallback on_finish, Config config)
    : IExecutor(TaskDevice::GPU, queue, std::move(on_finish), std::move(config)) {}

} // namespace vvision
