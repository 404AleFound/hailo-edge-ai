#pragma once

#include "core/task.hpp"

namespace vvision {

// 参数错误抛出 std::invalid_argument，模拟计算失败则返回 EpOutput。
Result mock(const MkParams& params);

// 供各设备执行器共用，检查任务类型后调用模拟算法。
Result executeMockTask(const Task& task);

} // namespace vvision
