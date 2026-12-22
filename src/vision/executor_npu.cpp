#include "vision/executor_npu.hpp"
#include "algorithm/mock.hpp"

#include <utility>

namespace vvision {

NPUExecutor::NPUExecutor(BQueue<WorkItem>& queue, FinishCallback on_finish)
    : NPUExecutor(queue, std::move(on_finish), Config{std::make_unique<MockAlgorithm>()}) {}

NPUExecutor::NPUExecutor(BQueue<WorkItem>& queue, FinishCallback on_finish, Config config)
    : IExecutor(TaskDevice::NPU, queue, std::move(on_finish), std::move(config)) {}

} // namespace vvision
