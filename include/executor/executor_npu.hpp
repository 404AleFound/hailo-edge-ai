#pragma once

#include "executor/executor.hpp"

namespace vvision {

class NPUExecutor final : public Executor {
public:
    NPUExecutor(BQueue<WorkItem>&, StartCallback, FinishCallback, BackendPtr = nullptr);
};

} // namespace vvision
