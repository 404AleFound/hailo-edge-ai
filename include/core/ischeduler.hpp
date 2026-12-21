#pragma once

#include "core/bqueue.hpp"
#include "core/context.hpp"

#include <memory>
#include <vector>

namespace vvision {

class IScheduler {
public:
    // 队列由 Pipeline 持有；没有对应 Executor 的设备队列须在启动前关闭。
    IScheduler(BQueue<Frame>& data_queue,
               BQueue<std::shared_ptr<Context>>& context_queue,
               BQueue<WorkItem>& cpu_queue,
               BQueue<WorkItem>& npu_queue,
               BQueue<WorkItem>& gpu_queue);

    virtual ~IScheduler() = default;
    IScheduler(const IScheduler&) = delete;
    IScheduler& operator=(const IScheduler&) = delete;

    // 单个调度线程按输入顺序登记 Context，成功后才创建任务。
    void run();
    void onTaskFinished(const WorkItem& item, Result result);

    // 事件回调函数
protected:
    bool onTaskAccepted(const WorkItem& item);                              // 入队前登记，由 Scheduler 回调
    bool onTaskCancelled(const WorkItem& item);                             // 接受任务失败，由 Scheduler 回调
    bool onTaskRunning(const WorkItem& item);                               // 可选的开始执行事件
    bool onTaskCompleted(const WorkItem& item, Result result);              // 执行成功，登记后继任务
    bool onTaskFailed(const WorkItem& item, Result result);                 // 执行失败，保存异常信息
    bool onContextAccepted(const std::shared_ptr<Context>& ctx);            // 接受上下文成功，由 Scheduler 回调
    bool onContextRejected(const std::shared_ptr<Context>& ctx);            // 接受上下文失败，由 Scheduler 回调

private:
    // 初始化时登记首批任务，计算完成后返回本次产生的后继任务。
    virtual void initialize(Context& ctx) = 0;
    virtual std::vector<Task> transition(const Frame& frame, const Task& task, const Result& result) = 0;

    // 分发事件函数
    bool dispatchContext(const std::shared_ptr<Context>& ctx);
    bool dispatchTask(WorkItem&& item);
    
    // 更新任务状态函数
    bool updateTaskState(const WorkItem& item, TaskState state);

    BQueue<Frame>& data_queue_;
    BQueue<std::shared_ptr<Context>>& context_queue_;
    BQueue<WorkItem>& cpu_queue_;
    BQueue<WorkItem>& npu_queue_;
    BQueue<WorkItem>& gpu_queue_;
};

} // namespace vvision
