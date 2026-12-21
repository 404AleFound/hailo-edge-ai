#pragma once

#include "core/bqueue.hpp"
#include "core/context.hpp"

#include <functional>
#include <memory>

namespace vvision {

class IScheduler {
public:
    using GraphFactory = std::function<std::unique_ptr<TaskGraph>()>;

    // 队列由 Pipeline 持有；每帧通过 graph_factory 创建独立的任务图。
    IScheduler(BQueue<Frame>& data_queue,
               BQueue<std::shared_ptr<Context>>& context_queue,
               GraphFactory graph_factory);

    virtual ~IScheduler() = default;
    IScheduler(const IScheduler&) = delete;
    IScheduler& operator=(const IScheduler&) = delete;

    // 单个调度线程按输入顺序登记 Context，成功后才创建任务。
    void run();
    void onTaskFinished(const WorkItem& item, Result result);

    // 事件回调函数
protected:
    bool onTaskAccepted(const WorkItem& item);                              // 入队前登记，由 Scheduler 回调
    TaskIds onTaskCancelled(const WorkItem& item);                          // 提交失败，返回取消时产生的后继任务
    bool onTaskRunning(const WorkItem& item);                               // 可选的开始执行事件
    bool onContextAccepted(const std::shared_ptr<Context>& ctx);            // 接受上下文成功，由 Scheduler 回调
    bool onContextRejected(const std::shared_ptr<Context>& ctx);            // 接受上下文失败，由 Scheduler 回调

private:
    // 分发事件函数
    bool dispatchContext(const std::shared_ptr<Context>& ctx);
    void dispatchTasks(const std::shared_ptr<Context>& ctx, TaskIds ids);
    virtual bool dispatchTask(WorkItem item) = 0;                           // 由具体调度器提交到设备队列

    BQueue<Frame>& data_queue_;
    BQueue<std::shared_ptr<Context>>& context_queue_;
    GraphFactory graph_factory_;
};

} // namespace vvision
