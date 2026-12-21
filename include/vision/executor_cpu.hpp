#pragma once

#include "core/iexecutor.hpp"

namespace vvision {

// 每个 CPU 队列对应一个执行线程，调度器必须比执行线程存活更久。
class CPUExecutor final : public IExecutor {
public:
    // 生命周期由 Pipeline 管理，不同设备的算法和回调可能被并发调用。
    using IExecutor::IExecutor;

private:
    Result executeTask(const WorkItem& item) override;
};

} // namespace vvision
