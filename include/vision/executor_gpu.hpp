#pragma once

#include "core/iexecutor.hpp"

namespace vvision {

class GPUExecutor final : public IExecutor {
public:
    using IExecutor::IExecutor;

private:
    Result executeTask(const WorkItem& item) override;
};

} // namespace vvision
