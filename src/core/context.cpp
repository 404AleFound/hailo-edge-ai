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

// =============================================================================================
// 任务生命周期管理
// =============================================================================================

bool
Context::initializeTask()
{
    bool initialized;
    try {
        initialized = graph_->initializeTask();
    } catch (...) {
        // 图已回滚初始任务，已登记的 Sink 不能一直等待。
        notifyIfFinished();
        throw;
    }

    // 初始化成功但没有初始任务时，也需要唤醒 Sink。
    notifyIfFinished();
    return initialized;
}

bool
Context::acceptTask(TaskId id)
{
    // 接受或开始执行时，回调异常也可能使最后一个任务结算为 Failed。
    const bool accepted = graph_->acceptTask(id);
    if (!accepted)
        notifyIfFinished();
    return accepted;
}

bool
Context::startTask(TaskId id)
{
    const bool started = graph_->startTask(id);
    if (!started)
        notifyIfFinished();
    return started;
}

bool
Context::completeTask(TaskId id, Result result)
{
    const bool completed = graph_->completeTask(id, std::move(result));
    notifyIfFinished();
    return completed;
}

bool
Context::failTask(TaskId id, Result result)
{
    const bool failed = graph_->failTask(id, std::move(result));
    notifyIfFinished();
    return failed;
}

bool
Context::cancelTask(TaskId id)
{
    const bool cancelled = graph_->cancelTask(id);
    notifyIfFinished();
    return cancelled;
}

// =============================================================================================
// 数据访问
// =============================================================================================

const Frame&
Context::data() const noexcept
{
    return data_;
}

std::size_t
Context::amount() const
{
    return graph_->amount();
}

const Task&
Context::getTask(TaskId id) const
{
    return graph_->getTask(id);
}

TaskState
Context::getState(TaskId id) const
{
    return graph_->getState(id);
}

const Result&
Context::getResult(TaskId id) const
{
    return graph_->getResult(id);
}

// =============================================================================================
// 上下文生命周期管理
// =============================================================================================

bool
Context::finished() const
{
    return graph_->finished();
}

void
Context::waitFinished() const
{
    std::unique_lock lock(mutex_);
    cv_.wait(lock, [this] { return finished(); });
}

void
Context::notifyIfFinished()
{
    if (!finished())
        return;

    // 与 waitFinished 使用同一把锁，避免在检查条件与进入等待之间错过通知。
    std::lock_guard guard(mutex_);
    cv_.notify_all();
}

} // namespace vvision
