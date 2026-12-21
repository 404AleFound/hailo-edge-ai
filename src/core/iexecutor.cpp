#include "core/iexecutor.hpp"

#include <exception>
#include <optional>
#include <stdexcept>
#include <utility>

namespace vvision {

IExecutor::IExecutor(BQueue<WorkItem>& queue, FinishCallback on_finish)
    : queue_(queue), on_finish_(std::move(on_finish))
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

Result IExecutor::execute(const WorkItem& item)
{
    try {
        return executeTask(item);
    } catch (...) {
        return Result{EpOutput{}, std::current_exception()};
    }
}

} // namespace vvision
