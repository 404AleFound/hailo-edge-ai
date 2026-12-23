#pragma once

#include "executor/executor.hpp"

namespace vvision {

class CpuExecutor final : public Executor {
public:
    CpuExecutor(BQueue<WorkItem>&, StartCallback, FinishCallback, BackendPtr = nullptr);
};

} // namespace vvision
