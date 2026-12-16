#pragma once

#include "../algorithms/algorithm.hpp"
#include "../core/task.hpp"
#include <functional>

namespace vvision {

using Completion = std::function<void(AlgorithmResult)>;

class IExecutor {
public:

    virtual ~IExecutor() = default;

    // Return false on rejection. Accepted work completes exactly once.

    virtual bool submit(WorkItem item, Completion done) = 0;

    virtual void waitAll() = 0;
};

class CPUExecutor {

};

class NPUExecutor {

};

class GPUExecutor {

};

} // namespace hailo_edge_ai::vision_v2
