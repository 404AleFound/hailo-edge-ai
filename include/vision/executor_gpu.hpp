#pragma once

#include "core/iexecutor.hpp"

namespace vvision {

class GPUExecutor final : public IExecutor {
public:
    GPUExecutor(BQueue<WorkItem>& queue, FinishCallback on_finish);

private:
    Result executeTask(const Frame& frame, const Task& task) override;
};

} // namespace vvision
