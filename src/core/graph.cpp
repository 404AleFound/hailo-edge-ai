#include "core/graph.hpp"

#include <exception>
#include <utility>

namespace vvision {

TaskIds TaskGraph::initialize(const Frame& frame)
{
    std::unique_lock lock(mutex_);
    if (phase_ != Phase::New)
        return {};

    phase_ = Phase::Initializing;
    lock.unlock();
    try {
        auto tasks = onInitialize(frame);
        lock.lock();
        auto ids = addTasksLocked(tasks);
        phase_ = Phase::Initialized;
        return ids;
    } catch (...) {
        if (!lock.owns_lock())
            lock.lock();
        // 初始化整批回退。已登记的帧可以结束，由 Context 通知等待者。
        phase_ = Phase::Initialized;
        throw;
    }
}

bool TaskGraph::acceptTask(TaskId id)
{
    return advanceTask(id, TaskState::Pending, TaskState::Accepted);
}

bool TaskGraph::startTask(TaskId id)
{
    return advanceTask(id, TaskState::Accepted, TaskState::Running);
}

bool TaskGraph::advanceTask(TaskId id, TaskState from, TaskState to)
{
    std::lock_guard guard(mutex_);
    if (id >= task_records_.size())
        return false;
    auto& record = task_records_[id];
    if (record.settling || record.state != from)
        return false;
    record.state = to;
    return true;
}

TaskIds TaskGraph::finishTask(TaskId id, Result result, const Frame& frame)
{
    return settleTask(id, std::move(result), frame);
}

TaskIds TaskGraph::cancelTask(TaskId id, const Frame& frame)
{
    return settleTask(id, std::nullopt, frame);
}

TaskIds TaskGraph::settleTask(TaskId id, std::optional<Result> result, const Frame& frame)
{
    std::unique_lock lock(mutex_);
    if (id >= task_records_.size())
        return {};

    auto& record = task_records_[id];
    using S = TaskState;
    // Accepted 可直接结算；Pending 只能取消，Running 只能完成或失败。
    const bool allowed = record.state == S::Accepted ||
                         (result && record.state == S::Running) ||
                         (!result && record.state == S::Pending);
    if (!allowed || record.settling)
        return {};

    // 同一任务的并发回调只能领取一次。deque 尾插不会使已有任务引用失效。
    record.settling = true;
    lock.unlock();
    TaskIds ready;
    try {
        TaskList tasks;
        TaskState terminal;
        if (!result) {
            terminal = S::Cancelled;
            tasks = onCancelled(frame, record.task);
        } else if (result->success()) {
            terminal = S::Completed;
            tasks = onCompleted(frame, record.task, *result);
        } else {
            terminal = S::Failed;
            tasks = onFailed(frame, record.task, *result);
        }

        lock.lock();
        if (result)
            record.result.emplace(std::move(*result));
        ready = addTasksLocked(tasks);
        record.state = terminal;
    } catch (...) {
        if (!lock.owns_lock())
            lock.lock();
        // 业务规则或后继登记失败，记录异常并结算，不递归触发失败钩子。
        record.result.emplace(Result{EpOutput{}, std::current_exception()});
        record.state = S::Failed;
    }
    record.settling = false;
    --unfinished_; // 先登记后继，再结算父任务，防止提前结束。
    return ready;
}

TaskIds TaskGraph::addTasksLocked(const TaskList& tasks)
{
    const auto first = task_records_.size();
    TaskIds ids;
    ids.reserve(tasks.size());
    try {
        for (const auto& task : tasks) {
            ids.push_back(task_records_.size());
            task_records_.emplace_back(task);
        }
    } catch (...) {
        while (task_records_.size() > first)
            task_records_.pop_back();
        throw;
    }
    unfinished_ += tasks.size();
    return ids;
}

std::size_t TaskGraph::amount() const
{
    std::lock_guard guard(mutex_);
    return task_records_.size();
}

const Task& TaskGraph::getTask(TaskId id) const
{
    std::lock_guard guard(mutex_);
    return task_records_.at(id).task;
}

TaskState TaskGraph::getState(TaskId id) const
{
    std::lock_guard guard(mutex_);
    return task_records_.at(id).state;
}

const Result& TaskGraph::getResult(TaskId id) const
{
    std::lock_guard guard(mutex_);
    return task_records_.at(id).result.value();
}

bool TaskGraph::finished() const
{
    std::lock_guard guard(mutex_);
    return phase_ == Phase::Initialized && unfinished_ == 0;
}

} // namespace vvision
