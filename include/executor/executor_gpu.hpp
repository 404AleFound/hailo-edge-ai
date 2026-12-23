#pragma once

#include "executor/executor.hpp"

namespace vvision {

class GpuExecutor final : public Executor {
public:
    GpuExecutor(BQueue<WorkItem>&, StartCallback, FinishCallback, BackendPtr = nullptr);
};

} // namespace vvision
