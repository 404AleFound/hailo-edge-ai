#include "core/iexecutor.hpp"

#include <exception>
#include <stdexcept>
#include <utility>

namespace vvision {

IExecutor::IExecutor(TaskDevice device, BQueue<WorkItem>& queue, FinishCallback on_finish,
                     Config config)
    : device_(device), queue_(queue), on_finish_(std::move(on_finish))
{
    if (!on_finish_)
        throw std::invalid_argument("Executor finish callback must not be empty");
    if (config.backend && config.backend->device() != device_)
        throw std::invalid_argument("Inference backend does not match executor");

    // 注册过程可能抛异常，未注册的算法也须在后端之前释放。
    backend_ = std::move(config.backend);
    auto algorithms = std::move(config.algorithms);
    for (auto& algorithm : algorithms)
        registerAlgorithm(std::move(algorithm));
}

void
IExecutor::registerAlgorithm(AlgorithmPtr algorithm)
{
    if (!algorithm)
        throw std::invalid_argument("Cannot register a null algorithm");

    const auto type = algorithm->taskType();
    if (!algorithms_.try_emplace(type, std::move(algorithm)).second)
        throw std::invalid_argument("Duplicate algorithm for task type");
}

bool
IExecutor::hasAlgorithm(TaskType type) const
{
    return algorithms_.find(type) != algorithms_.end();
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

        const auto it = algorithms_.find(task.type);
        if (it == algorithms_.end())
            throw std::invalid_argument("No algorithm registered for task type");

        return it->second->execute(item.ctx->data(), task);
    } catch (...) {
        return Result{EpOutput{}, std::current_exception()};
    }
}

} // namespace vvision
