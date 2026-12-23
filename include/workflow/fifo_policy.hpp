#pragma once

#include "common/types.hpp"
#include "framework/scheduling.hpp"

#include <optional>

namespace vvision {

// 依次按帧登记顺序和图内任务编号选择，任务接受和入队由 Scheduler 处理。
std::optional<WorkItem> fifoPolicy(const ActiveContexts&, TaskDevice);

} // namespace vvision
