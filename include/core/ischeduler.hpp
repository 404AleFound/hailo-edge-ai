#pragma once

#include "core/bqueue.hpp"
#include "core/context.hpp"

#include <functional>
#include <list>
#include <memory>
#include <mutex>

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

    // 事件回调函数
    using ActiveContexts = std::list<std::shared_ptr<Context>>;
    
    void    onTaskFinished(const WorkItem&, Result);                            // 任务完成，由 Executor  回调
    bool    onTaskAccepted(const WorkItem&);                                    // 入队成功，由 Scheduler 回调
    bool    onTaskCancelled(const WorkItem&);                                   // 入队失败，由 Scheduler 回调
    bool    onTaskRunning(const WorkItem&);                                     // 开始执行，由 Executor  回调
    bool    onContextAccepted(const std::shared_ptr<Context>&);                 // 接受上下文成功，由 Scheduler 回调
    bool    onContextRejected(const std::shared_ptr<Context>&);                 // 接受上下文失败，由 Scheduler 回调

private:
    struct Device {
        TaskDevice type;
        WorkItem item{};                                                        // 从入队前到结算结束一直占用名额
        bool settling{false};                                                   // 只有首次匹配的回调可以领取结算
    };

    // 分发事件函数
    bool    dispatchContext(const std::shared_ptr<Context>& ctx);
    void    dispatchTasks(std::unique_lock<std::mutex>& lock);
    void    releaseDevice(Device& device);

    // 用户自定义实现
    virtual WorkItem selectTask(const ActiveContexts&, TaskDevice) const = 0;   // 选择任务
    virtual bool dispatchTask(WorkItem) = 0;                                    // 由具体调度器提交到设备队列
private:
    /** 调度器持有的类成员 */
    BQueue<Frame>&                      data_queue_;
    BQueue<std::shared_ptr<Context>>&   context_queue_;
    GraphFactory                        graph_factory_;

    // Sink 可提前出队，另按登记顺序保留未完成的帧。
    std::mutex                          mutex_;
    ActiveContexts                      active_contexts_;
    Device                              devices_[3]{{TaskDevice::CPU}, {TaskDevice::NPU}, {TaskDevice::GPU}};
};

} // namespace vvision
