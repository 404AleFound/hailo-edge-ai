#include "framework/graph.hpp"

#include <deque>
#include <exception>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <utility>

namespace vvision {

// =============================================================================================
// 具体实现类的定义
// =============================================================================================

struct TaskGraph::Impl {
    explicit Impl(TaskCallbacks callbacks) : callbacks_(std::move(callbacks))
    {
        if (!callbacks_.onInitialized)
            throw std::invalid_argument("TaskGraph requires an initialization callback");
    }

    struct TaskRecord {
        explicit TaskRecord(const Task& input) : task(input) {}

        Task                    task;
        TaskState               state{TaskState::Pending};
        std::optional<Result>   result;
        bool                    transitioning{false};       // 回调期间不再接受同一任务的其他事件
    };

    enum class Phase { New, Initializing, Initialized };

    void                    addTasksLocked(const TaskList& tasks);
    static bool             canTransition(TaskState from, TaskState to);
    bool                    transition(TaskId id, TaskState to, std::optional<Result> result = std::nullopt);
    TaskList                invokeCallback(TaskState to, const Task& task, const std::optional<Result>& result) const;

    const TaskCallbacks     callbacks_;
    std::mutex              mutex_;
    std::deque<TaskRecord>  task_records_;
    std::size_t             unfinished_{0};
    Phase                   phase_{Phase::New};
};

// =============================================================================================
// 构造系列函数，遵循五法则
// =============================================================================================

TaskGraph::TaskGraph(TaskCallbacks callbacks)
    : impl_(std::make_unique<Impl>(std::move(callbacks))) {}

TaskGraph::~TaskGraph() = default;

// =============================================================================================
// 任务生命周期管理
// =============================================================================================

bool
TaskGraph::initializeTask()
{
    std::unique_lock lock(impl_->mutex_);
    if (impl_->phase_ != Impl::Phase::New)
        return false;

    impl_->phase_ = Impl::Phase::Initializing;
    lock.unlock();
    try {
        auto tasks = impl_->callbacks_.onInitialized();
        lock.lock();
        impl_->addTasksLocked(tasks);
    } catch (...) {
        if (!lock.owns_lock())
            lock.lock();
        // 初始化整批回退。已登记的图可以结束，由 Context 通知等待者。
        impl_->phase_ = Impl::Phase::Initialized;
        throw;
    }
    impl_->phase_ = Impl::Phase::Initialized;
    return true;
}

bool
TaskGraph::acceptTask(TaskId id)
{
    return impl_->transition(id, TaskState::Accepted);
}

bool
TaskGraph::startTask(TaskId id)
{
    return impl_->transition(id, TaskState::Running);
}

bool
TaskGraph::completeTask(TaskId id, Result result)
{
    return result.success() && impl_->transition(id, TaskState::Completed, std::move(result));
}

bool
TaskGraph::failTask(TaskId id, Result result)
{
    return !result.success() && impl_->transition(id, TaskState::Failed, std::move(result));
}

bool
TaskGraph::cancelTask(TaskId id)
{
    return impl_->transition(id, TaskState::Cancelled);
}

// =============================================================================================
// 任务登记与状态转换
// =============================================================================================

void
TaskGraph::Impl::addTasksLocked(const TaskList& tasks)
{
    const auto first = task_records_.size();
    try {
        for (const auto& task : tasks)
            task_records_.emplace_back(task);
    } catch (...) {
        // 同一批任务要么全部登记，要么全部回退。
        while (task_records_.size() > first)
            task_records_.pop_back();
        throw;
    }
    unfinished_ += tasks.size();
}

bool
TaskGraph::Impl::canTransition(TaskState from, TaskState to)
{
    switch (from) {
    case TaskState::Pending:
        return to == TaskState::Accepted ||
               to == TaskState::Cancelled;
    case TaskState::Accepted:
        // 允许未上报 Running 的执行器直接结算。
        return to == TaskState::Running ||
               to == TaskState::Completed ||
               to == TaskState::Failed ||
               to == TaskState::Cancelled;
    case TaskState::Running:
        return to == TaskState::Completed ||
               to == TaskState::Failed;
    default:
        return false;
    }
}

bool
TaskGraph::Impl::transition(TaskId id, TaskState to, std::optional<Result> result)
{
    std::unique_lock lock(mutex_);
    if (id >= task_records_.size())
        return false;

    auto& record = task_records_[id];
    if (record.transitioning || !canTransition(record.state, to))
        return false;

    // 回调在图锁外执行，不同任务可以并发。deque 尾插不会使已有任务引用失效。
    record.transitioning = true;
    lock.unlock();

    try {
        auto tasks = invokeCallback(to, record.task, result);
        lock.lock();
        if (result)
            record.result.emplace(std::move(*result));
        addTasksLocked(tasks);
    } catch (...) {
        if (!lock.owns_lock())
            lock.lock();
        // 回调或后继登记失败，保存异常并结算，不递归触发失败回调。
        record.result.emplace(Result{EpOutput{}, std::current_exception()});
        record.state = TaskState::Failed;
        record.transitioning = false;
        --unfinished_;
        return false;
    }

    record.state = to;
    record.transitioning = false;
    // 先登记后继，再结算父任务。接受和开始执行不减少未完成任务数。
    if (to == TaskState::Completed || to == TaskState::Failed || to == TaskState::Cancelled)
        --unfinished_;
    return true;
}

TaskList
TaskGraph::Impl::invokeCallback(TaskState to, const Task& task, const std::optional<Result>& result) const
{
    // 未配置回调时只转换任务状态，不派生后继。
    switch (to) {
    case TaskState::Accepted:
        if (callbacks_.onAccepted)
            return callbacks_.onAccepted(task);
        break;
    case TaskState::Running:
        if (callbacks_.onStarted)
            return callbacks_.onStarted(task);
        break;
    case TaskState::Completed:
        if (callbacks_.onCompleted)
            return callbacks_.onCompleted(task, result.value());
        break;
    case TaskState::Failed:
        if (callbacks_.onFailed)
            return callbacks_.onFailed(task, result.value());
        break;
    case TaskState::Cancelled:
        if (callbacks_.onCancelled)
            return callbacks_.onCancelled(task);
        break;
    case TaskState::Pending:
        break;
    }
    return {};
}

// =============================================================================================
// 任务信息查询
// =============================================================================================

std::size_t TaskGraph::amount() const
{
    std::lock_guard guard(impl_->mutex_);
    return impl_->task_records_.size();
}

const Task& TaskGraph::getTask(TaskId id) const
{
    std::lock_guard guard(impl_->mutex_);
    return impl_->task_records_.at(id).task;
}

TaskState TaskGraph::getState(TaskId id) const
{
    std::lock_guard guard(impl_->mutex_);
    return impl_->task_records_.at(id).state;
}

const Result& TaskGraph::getResult(TaskId id) const
{
    std::lock_guard guard(impl_->mutex_);
    return impl_->task_records_.at(id).result.value();
}

bool TaskGraph::finished() const
{
    std::lock_guard guard(impl_->mutex_);
    return impl_->phase_ == Impl::Phase::Initialized && impl_->unfinished_ == 0;
}

} // namespace vvision
