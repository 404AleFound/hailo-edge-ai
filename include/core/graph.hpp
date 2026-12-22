#pragma once

#include "core/frame.hpp"
#include "core/task.hpp"

#include <cstddef>
#include <deque>
#include <mutex>
#include <optional>
#include <vector>

namespace vvision {

// 每帧一个图实例。图负责状态结算，派生类只描述算法关系，不直接入队。
class TaskGraph {
public:
    using TaskIds = vvision::TaskIds;
    using TaskList = std::vector<Task>;

    virtual ~TaskGraph() = default;

    // 只返回本次新增的任务编号。重复或非法事件不再触发业务钩子。
    TaskIds         initTask(const Frame& frame);                               // 由 Scheduler 调用
    bool            acceptTask(TaskId id);                                         // 由 Scheduler 调用
    bool            startTask(TaskId id);                                          // 由 Scheduler 调用
    TaskIds         finishTask(TaskId id, Result result, const Frame& frame);   // 由 Executor 调用
    TaskIds         cancelTask(TaskId id, const Frame& frame);                  // 由 Executor 调用

    // 任务和已保存的结果在图存活期间保持有效。无结果时 getResult 抛出 bad_optional_access。
    std::size_t     amount() const;
    const Task&     getTask(TaskId id) const;
    TaskState       getState(TaskId id) const;
    const Result&   getResult(TaskId id) const;
    bool            finished() const;

private:
    // 回调在图锁外执行，不同任务的回调可能并发。失败和取消默认不派生后继。
    virtual TaskList onInitialize(const Frame& frame) const = 0;
    virtual TaskList onCompleted(const Frame& frame, const Task& task, const Result& result) const = 0;
    virtual TaskList onFailed(const Frame&, const Task&, const Result&) const { return {}; }
    virtual TaskList onCancelled(const Frame&, const Task&) const { return {}; }

    struct TaskRecord {
        explicit TaskRecord(const Task& input) : task(input) {}

        Task task;
        TaskState state{TaskState::Pending};
        std::optional<Result> result;
        bool settling{false};  // 已领取结算事件，后继登记完成前仍计入 unfinished_。
    };
    enum class Phase { New, Initializing, Initialized };

    TaskIds addTasksLocked(const TaskList& tasks);
    bool advanceTask(TaskId id, TaskState from, TaskState to);
    TaskIds settleTask(TaskId id, std::optional<Result> result, const Frame& frame);

    mutable std::mutex mutex_;
    std::deque<TaskRecord> task_records_;
    std::size_t unfinished_{0};
    
    Phase phase_{Phase::New};
};

} // namespace vvision
