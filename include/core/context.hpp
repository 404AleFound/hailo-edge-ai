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
    const Frame& data() const noexcept;                                     // 得到上下文包裹的数据的不可变引用
    std::size_t amount() const;                                             // 得到当前上下文中的任务总数
    const Task& getTask(TaskId) const;                                      // 得到给定 id 的任务的不可变引用
    TaskState getState(TaskId) const;                                       // 按值返回给定 id 的任务状态快照
    const Result& getResult(TaskId) const;                                  // 得到给定 id 的任务的计算结果的不可变引用

    // 图负责登记与结算，如发生派生任务状态变化，则返回对应任务的编号。
    TaskIds initTask();
    bool acceptTask(TaskId);
    bool startTask(TaskId);
    TaskIds finishTask(TaskId, Result);
    TaskIds cancelTask(TaskId);

    // 生命周期管理，并发安全
    bool finished() const;
    void waitFinished() const;

private:

    void notifyIfFinished();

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
