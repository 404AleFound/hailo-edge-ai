#pragma once

#include "executor/executor.hpp"

namespace vvision {

class CPUExecutor final : public Executor {
public:
    CPUExecutor(BQueue<WorkItem>&, StartCallback, FinishCallback, BackendPtr = nullptr);
};

} // namespace vvision
