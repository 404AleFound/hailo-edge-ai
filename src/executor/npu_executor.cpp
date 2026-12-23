#include "executor/npu_executor.hpp"

#include <utility>

namespace vvision {

NpuExecutor::NpuExecutor(BQueue<WorkItem>& queue, StartCallback on_start,
                         FinishCallback on_finish, BackendPtr backend)
    : Executor(TaskDevice::NPU, queue, std::move(on_start), std::move(on_finish),
               std::move(backend)) {}

} // namespace vvision
