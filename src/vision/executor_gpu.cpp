#include "vision/executor_gpu.hpp"
#include "algorithm/mock.hpp"

#include <stdexcept>
#include <variant>

namespace vvision {

Result
GPUExecutor::executeTask(const WorkItem& item)
{
    const auto& task = item.ctx->getTask(item.taskid);
    if (task.device != TaskDevice::GPU || task.type != TaskType::Mock)
        throw std::invalid_argument("Unsupported GPU task");
    return mock(std::get<MkParams>(task.params));
}

} // namespace vvision
