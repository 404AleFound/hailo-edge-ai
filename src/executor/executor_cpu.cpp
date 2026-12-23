#include "executor/executor_cpu.hpp"

#include <utility>

namespace vvision {

CPUExecutor::CPUExecutor(BQueue<WorkItem>& queue, StartCallback on_start,
                         FinishCallback on_finish, BackendPtr backend)
    : Executor(TaskDevice::CPU, queue, std::move(on_start), std::move(on_finish),
               std::move(backend)) {}

} // namespace vvision
