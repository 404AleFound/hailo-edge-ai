#pragma once

#include "executor/executor.hpp"

namespace vvision {

class GPUExecutor final : public Executor {
public:
    GPUExecutor(BQueue<WorkItem>&, StartCallback, FinishCallback, BackendPtr = nullptr);
};

} // namespace vvision
