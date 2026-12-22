#pragma once

#include "core/iexecutor.hpp"

namespace vvision {

class NPUExecutor final : public IExecutor {
public:
    // 默认只注册 Mock。显式传入配置时仅使用指定的后端和算法。
    NPUExecutor(BQueue<WorkItem>& queue, FinishCallback on_finish);
    NPUExecutor(BQueue<WorkItem>& queue, FinishCallback on_finish, Config config);
};

} // namespace vvision
