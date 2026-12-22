#pragma once

#include "core/iexecutor.hpp"

namespace vvision {

class GPUExecutor final : public IExecutor {
public:
    // 默认只注册 Mock。显式传入配置时仅使用指定的后端和算法。
    GPUExecutor(BQueue<WorkItem>& queue, FinishCallback on_finish);
    GPUExecutor(BQueue<WorkItem>& queue, FinishCallback on_finish, Config config);
};

} // namespace vvision
