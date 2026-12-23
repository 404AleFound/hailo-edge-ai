#pragma once

#include "common/bqueue.hpp"
#include "common/types.hpp"
#include "framework/scheduling.hpp"
#include "framework/task.hpp"

#include <memory>
#include <mutex>

namespace vvision {

// Scheduler 为每帧创建上下文，按策略将就绪任务派发到设备队列。
// 每个 Executor 独立取出任务，队列容量决定可缓存的任务数。
class Scheduler final {
public:
    // 所有队列均由 Pipeline 持有，生命周期覆盖 Scheduler。
    Scheduler(BQueue<Frame>&,
              BQueue<std::shared_ptr<Context>>&,
              BQueue<WorkItem>&,
              BQueue<WorkItem>&,
              BQueue<WorkItem>&,
              TaskCallbacksFactory,
              SchedulePolicy);

    ~Scheduler() = default;
    Scheduler(const Scheduler&) = delete;
    Scheduler(Scheduler&&) = delete;
    Scheduler& operator=(const Scheduler&) = delete;
    Scheduler& operator=(Scheduler&&) = delete;

    // 输入排空后停止登记新帧，已提交的任务仍可通过回调派生后继。
    void run();

    // Executor 按工作项报告执行事件。
    bool onTaskStarted(const WorkItem&);               // 返回 false 时跳过该任务
    void onTaskFinished(const WorkItem&, Result);       // 根据 Result 区分执行成功与失败

private:
    // 上下文登记事件，仅通知登记结果，不改变任务图状态。
    void onContextAccepted(const std::shared_ptr<Context>&) noexcept {}  // 已进入 Sink 队列
    void onContextRejected(const std::shared_ptr<Context>&) noexcept {}  // 未能进入 Sink 队列

    // Scheduler 内部触发的任务事件。
    bool onTaskInitialized(const std::shared_ptr<Context>&);  // 登记上下文后初始化任务图
    bool onTaskAccepted(const WorkItem&);                     // 调度器接受任务后再尝试入队
    bool onTaskCancelled(const WorkItem&);                    // 取消无法派发的任务

    // 上下文管理
    void dispatchContext(const std::shared_ptr<Context>&);    // 先向 Sink 登记，再初始化任务图
    void removeFinishedContexts();                            // 由 dispatchTasks 持锁调用，移除已完成的上下文

    // 内部管理调度锁，调用调度策略和任务回调时释放锁。
    void dispatchTasks();

    // 每次选取一个就绪任务。队列满或关闭时调用 onTaskCancelled，不重试。
    // 任务状态发生变化时返回 true，要求继续扫描就绪任务。
    bool dispatchTask(const ActiveContexts&, TaskDevice);
    BQueue<WorkItem>& queueFor(TaskDevice);

private:
    // 输入输出队列
    BQueue<Frame>&                    data_queue_;          // 原始图像帧输入队列
    BQueue<std::shared_ptr<Context>>& context_queue_;       // 按登记顺序向 Sink 提交上下文

    // 设备任务队列
    BQueue<WorkItem>&                 cpu_queue_;
    BQueue<WorkItem>&                 npu_queue_;
    BQueue<WorkItem>&                 gpu_queue_;

    // 外部注入的业务规则
    TaskCallbacksFactory              callbacks_factory_;   // 根据输入帧生成任务回调
    SchedulePolicy                    policy_;              // 为指定设备选择就绪任务

    // 活跃上下文及其并发保护
    std::mutex                        mutex_;
    ActiveContexts                    active_contexts_;     // 按登记顺序维护活跃上下文
};

} // namespace vvision
