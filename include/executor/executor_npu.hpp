#pragma once

#include "executor/executor.hpp"

namespace vvision {

class NpuExecutor final : public Executor {
public:
    NpuExecutor(BQueue<WorkItem>&, StartCallback, FinishCallback, BackendPtr = nullptr);
};

} // namespace vvision
