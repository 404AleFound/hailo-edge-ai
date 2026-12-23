#pragma once

#include "common/types.hpp"

#include <functional>
#include <list>
#include <memory>
#include <optional>

namespace vvision {

class Context;

// 设备队列中的工作项，通过上下文和任务编号定位任务。
struct WorkItem {
    TaskId                   taskid;
    std::shared_ptr<Context> ctx;
};

// 按登记顺序维护的活跃上下文集合。
using ActiveContexts = std::list<std::shared_ptr<Context>>;

// 从活跃上下文中选择指定设备的就绪任务，未找到时返回 std::nullopt。
// 输入线程和 Executor 可并发调用策略。策略应自行同步共享状态，不保留列表引用或迭代器。
using SchedulePolicy = std::function<
    std::optional<WorkItem>(const ActiveContexts&, TaskDevice)
>;

} // namespace vvision
