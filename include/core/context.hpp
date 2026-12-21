#pragma once

#include "core/task.hpp"
#include "core/frame.hpp"

#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

namespace vvision {

class Context {
public:
    explicit Context(Frame input);
    
    // 数据管理，返回图像帧数据
    const Frame& data() const noexcept;
    std::size_t amount() const;

    // 任务管理，并发安全
    bool createTask(TaskDevice device, TaskType type, TaskParams params);
    const Task& getTask(TaskId id) const;

    // 状态管理，并发安全
    bool updateState(TaskId id, TaskState next);
    TaskState getState(TaskId id) const;

    // 结果管理，并发安全
    bool finishTask(TaskId id, Result result, const std::vector<Task>& successors = {});
    const Result& getResult(TaskId id) const;

    // 生命周期管理，并发安全
    std::size_t finishInitialization();                         // 返回初始任务数，无任务时直接结束
    void waitFinished() const;

private:
    // 无锁工具函数
    void addTaskNoLocked(const Task& task);
    bool updateStateNoLocked(TaskId id, TaskState next);
    void tryFinishNoLocked();

    struct TaskRecord {
        TaskId id;
        Task task;
        TaskState state{TaskState::Pending};
        std::optional<Result> result;
    };

    const Frame data_;                                          // 当前上下文包含的帧数据
    std::deque<TaskRecord> task_records_;                       // 当前上下文对应的任务 
    bool finished_;                                             // 当前上下文对应的任务是否全部完成
    std::size_t unfinished_;                                    // 当前上下文未完成的任务数量

    mutable std::mutex mutex_;                                  // 并发保护，互斥锁，允许 const 函数修改
    mutable std::condition_variable cv_;                        // 并发保护，条件变量，允许 const 函数修改
};

struct WorkItem {
    TaskId taskid;
    std::shared_ptr<Context> ctx;
};

} // namespace vvision
