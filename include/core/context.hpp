#pragma once

#include "core/task.hpp"
#include "core/frame.hpp"
#include "core/graph.hpp"

#include <condition_variable>
#include <cstddef>
#include <memory>
#include <mutex>

namespace vvision {

class Context final {
public:
    // 构造系列函数，五原则，独占一帧和一份未初始化的任务图。
    Context(Frame input, std::unique_ptr<TaskGraph> graph);
    ~Context() = default;
    Context(const Context&) = delete;
    Context(Context&&) = delete;
    Context& operator=(const Context&) = delete;
    Context& operator=(Context&&) = delete;

    // 任务生命周期管理，由图负责状态转换和后继任务登记
    bool            initializeTask();
    bool            acceptTask(TaskId);
    bool            startTask(TaskId);
    bool            completeTask(TaskId, Result);
    bool            failTask(TaskId, Result);
    bool            cancelTask(TaskId);

    // 数据访问
    const Frame&    data() const noexcept;                      // 得到上下文包裹的数据的不可变引用
    std::size_t     amount() const;                             // 得到当前上下文中的任务总数
    const Task&     getTask(TaskId) const;                      // 得到给定 id 的任务的不可变引用
    TaskState       getState(TaskId) const;                     // 按值返回给定 id 的任务状态快照
    const Result&   getResult(TaskId) const;                    // 得到给定 id 的任务的计算结果的不可变引用

    // 上下文生命周期管理
    bool            finished() const;
    void            waitFinished() const;

private:
    void notifyIfFinished();

    const Frame                     data_;
    std::unique_ptr<TaskGraph>      graph_;

    mutable std::mutex              mutex_;
    mutable std::condition_variable cv_;
};

struct WorkItem {
    TaskId taskid;
    std::shared_ptr<Context> ctx;
};

} // namespace vvision
