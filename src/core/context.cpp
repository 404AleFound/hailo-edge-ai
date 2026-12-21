#include "core/context.hpp"

#include <utility>

namespace vvision {

Context::Context(Frame input) : data_(std::move(input)) {
    unfinished_ = 0;
    finished_ = false;
}

// =============================================================================================
// 数据管理，返回图像帧数据
// =============================================================================================

/** 获得图像帧数据的一份不可变引用 */
const Frame& 
Context::data() const noexcept
{
    return data_;
}

/** 返回上下文中的任务数量 */
std::size_t 
Context::amount() const
{
    std::lock_guard guard(mutex_);
    return task_records_.size();
}

// =============================================================================================
// 任务管理，并发安全
// =============================================================================================

/** 添加一个任务，默认为 Pending 状态 */
bool 
Context::createTask(TaskDevice device, TaskType type, TaskParams params)
{
    std::lock_guard guard(mutex_);

    if (finished_)
        return false;

    addTaskNoLocked(Task{device, type, std::move(params)});
    return true;
}

/** 得到一个任务的不可变引用 */
const Task&
Context::getTask(TaskId id) const
{
    std::lock_guard guard(mutex_);
    return task_records_.at(id).task;
}

// =============================================================================================
// 状态管理，并发安全
// =============================================================================================

/** 更新任务状态，可能导致相关任务状态连锁更新 */
bool 
Context::updateState(TaskId id, TaskState next)
{
    std::lock_guard guard(mutex_);

    if (next == TaskState::Completed || next == TaskState::Failed)
        return false;

    return updateStateNoLocked(id, next);
}

/** 得到一个任务的状态 */
TaskState
Context::getState(TaskId id) const
{
    std::lock_guard guard(mutex_);
    return task_records_.at(id).state;
}

// =============================================================================================
// 结果管理，并发安全
// =============================================================================================

/** 结束一个任务，并将其相关的任务的状态连锁更新 */
bool
Context::finishTask(TaskId id, Result result, const std::vector<Task>& successors)
{
    std::lock_guard guard(mutex_);

    if (finished_ || id >= task_records_.size())
        return false;

    auto& record = task_records_[id];
    if (record.state != TaskState::Accepted && record.state != TaskState::Running)
        return false;

    const auto next = result.success() ? TaskState::Completed : TaskState::Failed;
    const TaskId begin = task_records_.size();

    // 先登记后继，再结算当前任务，防止中途唤醒输出线程
    try {
        for (const auto& task : successors)
            addTaskNoLocked(task);

        record.result.emplace(std::move(result));
    } catch (...) {
        // 只回退本次追加的任务，保留其他分支
        while (task_records_.size() > begin) {
            task_records_.pop_back();
            --unfinished_;
        }
        throw;
    }

    return updateStateNoLocked(id, next);
}

/** 得到一个任务计算结果的不可变引用 */
const Result&
Context::getResult(TaskId id) const
{
    std::lock_guard guard(mutex_);
    return task_records_.at(id).result.value();
}

// =============================================================================================
// 生命周期管理，并发安全
// =============================================================================================

std::size_t
Context::finishInitialization()
{
    std::lock_guard guard(mutex_);
    tryFinishNoLocked();
    return task_records_.size();
}

void
Context::waitFinished() const
{
    std::unique_lock guard(mutex_);

    cv_.wait(guard, [this] {
        return finished_;
    });
}

// =============================================================================================
// 无锁工具函数
// =============================================================================================

void
Context::tryFinishNoLocked()
{
    if (finished_ || unfinished_ != 0)
        return;

    finished_ = true;
    cv_.notify_all();
}


bool
Context::updateStateNoLocked(TaskId id, TaskState next)
{
    if (finished_ || id >= task_records_.size())
        return false;

    auto& current = task_records_[id].state;

    switch (current) {
    case TaskState::Pending:
        if (next != TaskState::Accepted && next != TaskState::Cancelled)
            return false;
        break;
    case TaskState::Accepted:
        // 没有开始回调时，允许任务直接结算
        if (next != TaskState::Running &&
            next != TaskState::Failed && 
            next != TaskState::Cancelled)
            return false;
        break;
    case TaskState::Running:
        if (next != TaskState::Completed && 
            next != TaskState::Failed)
            return false;
        break;
    default:
        return false;
    }

    current = next;

    if (next == TaskState::Completed || next == TaskState::Failed || next == TaskState::Cancelled) {
        --unfinished_;
        tryFinishNoLocked();
    }

    return true;
}

void
Context::addTaskNoLocked(const Task& task)
{
    task_records_.push_back(TaskRecord{
        task_records_.size(),
        task,
        TaskState::Pending,
        std::nullopt
    });

    ++unfinished_;
}

} // namespace vvision
