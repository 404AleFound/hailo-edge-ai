#pragma once

#include "core/task.hpp"

namespace vvision {

// 参数错误抛出 std::invalid_argument，模拟计算失败则返回 EpOutput。
Result mock(const MkParams& params);

} // namespace vvision
