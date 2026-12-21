#include "core/context.hpp"

#include <stdexcept>
#include <utility>

namespace vvision {

Context::Context(Frame input, std::unique_ptr<TaskGraph> graph)
    : data_(std::move(input)), graph_(std::move(graph))
{
    if (!graph_)
        throw std::invalid_argument("Context requires a task graph");
}

const Frame& Context::data() const noexcept
{
    return data_;
}

std::size_t Context::amount() const
{
    return graph_->amount();
}

const Task& Context::getTask(TaskId id) const
{
    return graph_->getTask(id);
}

TaskState Context::getState(TaskId id) const
{
    return graph_->getState(id);
}

const Result& Context::getResult(TaskId id) const
{
    return graph_->getResult(id);
}

TaskIds Context::initialize()
{
    TaskIds ids;
    try {
        ids = graph_->initialize(data_);
    } catch (...) {
        // 图已回滚初始任务，已登记的 Sink 不能一直等待。
        notifyIfFinished();
        throw;
    }
    notifyIfFinished();
    return ids;
}

bool Context::acceptTask(TaskId id)
{
    return graph_->acceptTask(id);
}

bool Context::startTask(TaskId id)
{
    return graph_->startTask(id);
}

TaskIds Context::finishTask(TaskId id, Result result)
{
    auto ids = graph_->finishTask(id, std::move(result), data_);
    notifyIfFinished();
    return ids;
}

TaskIds Context::cancelTask(TaskId id)
{
    auto ids = graph_->cancelTask(id, data_);
    notifyIfFinished();
    return ids;
}

bool Context::finished() const
{
    return graph_->finished();
}

void Context::waitFinished() const
{
    std::unique_lock lock(mutex_);
    cv_.wait(lock, [this] { return finished(); });
}

void Context::notifyIfFinished()
{
    if (!finished())
        return;

    // 与 waitFinished 使用同一把锁，避免在检查条件与进入等待之间错过通知。
    std::lock_guard guard(mutex_);
    cv_.notify_all();
}

} // namespace vvision
