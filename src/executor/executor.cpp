#include "executor/executor.hpp"
#include "framework/context.hpp"

#include <exception>
#include <stdexcept>
#include <utility>

namespace vvision {

Executor::Executor(TaskDevice device, BQueue<WorkItem>& queue,
                   StartCallback on_start, FinishCallback on_finish, BackendPtr backend)
    : device_(device),
      queue_(queue),
      on_start_(std::move(on_start)),
      on_finish_(std::move(on_finish)),
      backend_(std::move(backend))
{
    if (!on_start_)
        throw std::invalid_argument("Executor start callback must not be empty");
    if (!on_finish_)
        throw std::invalid_argument("Executor finish callback must not be empty");
    if (backend_ && backend_->device() != device_)
        throw std::invalid_argument("Inference backend does not match executor");
}

void
Executor::registerAlgorithm(AlgorithmPtr algorithm)
{
    if (!algorithm)
        throw std::invalid_argument("Cannot register a null algorithm");

    const auto type = algorithm->taskType();
    if (!algorithms_.try_emplace(type, std::move(algorithm)).second)
        throw std::invalid_argument("Duplicate algorithm for task type");
}

TaskDevice
Executor::device() const noexcept
{
    return device_;
}

bool
Executor::hasAlgorithm(TaskType type) const
{
    return algorithms_.find(type) != algorithms_.end();
}

void
Executor::run()
{
    runImpl();
}

void
Executor::runImpl()
{
    while (auto item = waitTask()) {
        if (!onTaskStarted(*item))
            continue;

        onTaskFinished(*item, execute(*item));
    }
}

std::optional<WorkItem>
Executor::waitTask()
{
    return queue_.waitPop();
}

std::optional<WorkItem>
Executor::tryTask()
{
    return queue_.tryPop();
}

bool
Executor::onTaskStarted(const WorkItem& item)
{
    return on_start_(item);
}

void
Executor::onTaskFinished(const WorkItem& item, Result result)
{
    on_finish_(item, std::move(result));
}

Algorithm&
Executor::getAlgorithm(TaskType type)
{
    const auto it = algorithms_.find(type);
    if (it == algorithms_.end())
        throw std::invalid_argument("No algorithm registered for task type");

    return *it->second;
}

Result
Executor::execute(const WorkItem& item)
{
    try {
        if (!item.ctx)
            throw std::invalid_argument("Missing task context");

        const auto& task = item.ctx->getTask(item.taskid);
        if (task.device != device_)
            throw std::invalid_argument("Task device does not match executor");

        return getAlgorithm(task.type).execute(item.ctx->data(), task);
    } catch (...) {
        return Result{EpOutput{}, std::current_exception()};
    }
}

} // namespace vvision
