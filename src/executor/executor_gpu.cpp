#include "executor/executor_gpu.hpp"

#include <utility>

namespace vvision {

GpuExecutor::GpuExecutor(BQueue<WorkItem>& queue, StartCallback on_start,
                         FinishCallback on_finish, BackendPtr backend)
    : Executor(TaskDevice::GPU, queue, std::move(on_start), std::move(on_finish),
               std::move(backend)) {}

} // namespace vvision
