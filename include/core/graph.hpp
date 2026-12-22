#pragma once

#include "core/task.hpp"

#include <cstddef>
#include <functional>
#include <memory>
#include <vector>

namespace vvision {

// 图负责状态结算，外部通过回调定义算法关系，不直接入队。
class TaskGraph final {
public:
    using TaskList = std::vector<Task>;

    // 回调返回本次派生的任务，由图统一登记。
    struct Callbacks {
        std::function<TaskList()>                               onInitialized;
        std::function<TaskList(const Task&)>                    onAccepted;
        std::function<TaskList(const Task&)>                    onStarted;
        std::function<TaskList(const Task&, const Result&)>     onCompleted;
        std::function<TaskList(const Task&, const Result&)>     onFailed;
        std::function<TaskList(const Task&)>                    onCancelled;
    };

    // 构造系列函数，遵循五法则
    explicit TaskGraph(Callbacks callbacks);
    ~TaskGraph();
    TaskGraph(const TaskGraph&) = delete;
    TaskGraph(TaskGraph&&) = delete;
    TaskGraph& operator=(const TaskGraph&) = delete;
    TaskGraph& operator=(TaskGraph&&) = delete;

    // 任务生命周期管理，返回本次状态转换是否成功
    bool            initializeTask();                           // 触发 onInitialized
    bool            acceptTask(TaskId);                         // 触发 onAccepted
    bool            startTask(TaskId);                          // 触发 onStarted
    bool            completeTask(TaskId, Result);               // 触发 onCompleted
    bool            failTask(TaskId, Result);                   // 触发 onFailed
    bool            cancelTask(TaskId);                         // 触发 onCancelled

    // 任务信息查询
    std::size_t     amount() const;                             // 查询当前图中的任务数量
    const Task&     getTask(TaskId id) const;                   // 查询指定 id 的任务
    TaskState       getState(TaskId id) const;                  // 查询指定 id 的任务的状态
    const Result&   getResult(TaskId id) const;                 // 查询指定 id 的任务的结果
    bool            finished() const;                           // 查询当前任务图是否完成

private:
    // 具体的内部实现
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace vvision
