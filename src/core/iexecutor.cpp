#include "core/iexecutor.hpp"

#include <exception>
#include <stdexcept>
#include <utility>

namespace vvision {

IExecutor::IExecutor(TaskDevice device, BQueue<WorkItem>& queue, FinishCallback on_finish)
    : device_(device), queue_(queue), on_finish_(std::move(on_finish))
{
    if (!on_finish_)
        throw std::invalid_argument("Executor finish callback must not be empty");
}

void IExecutor::run()
{
    while (auto item = queue_.waitPop()) {
        auto result = execute(*item);
        // 每个取出的任务只报告一次结果，回调不得抛出异常。
        on_finish_(*item, std::move(result));
    }
}

Result
IExecutor::execute(const WorkItem& item)
{
    try {
        if (!item.ctx)
            throw std::invalid_argument("Missing task context");

        const auto& task = item.ctx->getTask(item.taskid);
        if (task.device != device_)
            throw std::invalid_argument("Task device does not match executor");

        return executeTask(item.ctx->data(), task);
    } catch (...) {
        return Result{EpOutput{}, std::current_exception()};
    }
}

} // namespace vvision
