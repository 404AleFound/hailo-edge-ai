#pragma once

#include "../algorithms/algorithm.hpp"
#include "../core/task.hpp"
#include <functional>

namespace vvision {

using Completion = std::function<void(const WorkItem&, AlgorithmResult)>;

class IExecutor {
public:

    virtual ~IExecutor() = default;

    // 工作线程从调度器领取任务，完成回调由创建执行器时指定。
    virtual void start() = 0;
    virtual void waitAll() = 0;
    virtual void shutdown() = 0;
};

class NPUExecutor {

};

class GPUExecutor {

};

} // namespace vvision
