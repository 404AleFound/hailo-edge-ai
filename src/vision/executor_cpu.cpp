#include "vision/executor_cpu.hpp"
#include "algorithm/mock.hpp"

#include <stdexcept>
#include <variant>

namespace vvision {

Result
CPUExecutor::executeTask(const WorkItem& item)
{
    const auto& task = item.ctx->getTask(item.taskid);
    if (task.device != TaskDevice::CPU || task.type != TaskType::Mock)
        throw std::invalid_argument("Unsupported CPU task");
    return mock(std::get<MkParams>(task.params));
}

} // namespace vvision
