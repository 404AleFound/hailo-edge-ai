#include "vision/executor_npu.hpp"
#include "algorithm/mock.hpp"

#include <stdexcept>
#include <variant>

namespace vvision {

Result
NPUExecutor::executeTask(const WorkItem& item)
{
    const auto& task = item.ctx->getTask(item.taskid);
    if (task.device != TaskDevice::NPU || task.type != TaskType::Mock)
        throw std::invalid_argument("Unsupported NPU task");
    return mock(std::get<MkParams>(task.params));
}

} // namespace vvision
