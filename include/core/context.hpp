#pragma once

#include "core/task.hpp"
#include "core/frame.hpp"
#include "core/graph.hpp"

#include <condition_variable>
#include <cstddef>
#include <memory>
#include <mutex>

namespace vvision {

class Context {
public:
    // 每个 Context 独占一份未初始化的任务图。
    Context(Frame input, std::unique_ptr<TaskGraph> graph);

    // 数据访问
    const Frame&    data() const noexcept;
    std::size_t     amount() const;
    const Task&     getTask(TaskId) const;
    TaskState       getState(TaskId) const;
    const Result&   getResult(TaskId) const;

    // 图负责登记与结算，返回本次新增的待派发任务编号。
    TaskIds         initTask();
    bool            acceptTask(TaskId);
    bool            startTask(TaskId);
    TaskIds         finishTask(TaskId, Result);
    TaskIds         cancelTask(TaskId);

    // 生命周期管理，并发安全
    bool            finished() const;
    void            waitFinished() const;

private:
    void            notifyIfFinished();

    const Frame data_;
    std::unique_ptr<TaskGraph> graph_;
    // 仅协调等待与通知，任务状态由 TaskGraph 自行加锁。
    mutable std::mutex mutex_;
    mutable std::condition_variable cv_;
};

struct WorkItem {
    TaskId taskid;
    std::shared_ptr<Context> ctx;
};

} // namespace vvision
