#pragma once

#include "core/iexecutor.hpp"

namespace vvision {

class NPUExecutor final : public IExecutor {
public:
    NPUExecutor(BQueue<WorkItem>& queue, FinishCallback on_finish);

private:
    Result executeTask(const Frame& frame, const Task& task) override;
};

} // namespace vvision
