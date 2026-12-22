#include "core/scheduler.hpp"

#include <algorithm>
#include <iostream>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace vvision {

// =============================================================================================
// 具体实现类的定义
// =============================================================================================

struct Scheduler::Impl {
    struct Device {
        TaskDevice          type;                   // 设备类型
        BQueue<WorkItem>&   queue;                  // 设备任务队列
        WorkItem            item{};                 // 从入队到结算结束一直占用名额
        bool                handling{false};        // 正在处理开始或结束事件
    };

    Impl(BQueue<Frame>& data_queue,
         BQueue<std::shared_ptr<Context>>& context_queue,
         BQueue<WorkItem>& cpu_queue,
         BQueue<WorkItem>& npu_queue,
         BQueue<WorkItem>& gpu_queue,
         ContextFactory context_factory,
         SchedulePolicy policy);

    void    dispatchContext(const std::shared_ptr<Context>& ctx);
    void    dispatchTasks(std::unique_lock<std::mutex>& lock);
    bool    dispatchTask(const ActiveContexts& contexts, Device& device);
    Device* findDeviceLocked(const WorkItem& item);

    BQueue<Frame>&                      data_queue_;
    BQueue<std::shared_ptr<Context>>&   context_queue_;
    ContextFactory                      context_factory_;
    SchedulePolicy                      policy_;

    std::mutex                          mutex_;
    ActiveContexts                      active_contexts_;
    Device                              devices_[3];
    bool                                dispatching_{false};
    bool                                reschedule_{false};
    bool                                input_closed_{false};
};

// =============================================================================================
// 构造系列函数，遵循五法则
// =============================================================================================

Scheduler::Impl::Impl(BQueue<Frame>& data_queue,
                      BQueue<std::shared_ptr<Context>>& context_queue,
                      BQueue<WorkItem>& cpu_queue,
                      BQueue<WorkItem>& npu_queue,
                      BQueue<WorkItem>& gpu_queue,
                      ContextFactory context_factory,
                      SchedulePolicy policy)
    : data_queue_(data_queue),
      context_queue_(context_queue),
      context_factory_(std::move(context_factory)),
      policy_(std::move(policy)),
      devices_{{TaskDevice::CPU, cpu_queue}, {TaskDevice::NPU, npu_queue}, {TaskDevice::GPU, gpu_queue}}
{
    if (!context_factory_ || !policy_)
        throw std::invalid_argument("Scheduler requires a context factory and a schedule policy");
}

Scheduler::Scheduler(BQueue<Frame>& data_queue,
                     BQueue<std::shared_ptr<Context>>& context_queue,
                     BQueue<WorkItem>& cpu_queue,
                     BQueue<WorkItem>& npu_queue,
                     BQueue<WorkItem>& gpu_queue,
                     ContextFactory context_factory,
                     SchedulePolicy policy)
    : impl_(std::make_unique<Impl>(data_queue, context_queue, cpu_queue, npu_queue, gpu_queue,
                                   std::move(context_factory), std::move(policy))) {}

Scheduler::~Scheduler() = default;

// =============================================================================================
// 上下文登记
// =============================================================================================

void
Scheduler::run()
{
    while (auto frame = impl_->data_queue_.waitPop()) {
        std::shared_ptr<Context> ctx;
        try {
            ctx = impl_->context_factory_(std::move(*frame));
        } catch (...) {
            std::clog << "[Scheduler] Context setup failed; dropping input\n";
            continue;
        }
        if (!ctx || ctx->amount() != 0 || ctx->finished()) {
            std::clog << "[Scheduler] Expected a new context; dropping input\n";
            continue;
        }
        impl_->dispatchContext(ctx);
    }

    // 输入排空后不再登记新帧，在途任务仍可通过执行回调派生后继。
    std::unique_lock lock(impl_->mutex_);
    impl_->input_closed_ = true;
    impl_->dispatchTasks(lock);
}

void
Scheduler::Impl::dispatchContext(const std::shared_ptr<Context>& ctx)
{
    // 先分配活跃帧节点，避免向 Sink 登记后因分配失败而遗漏该帧。
    ActiveContexts incoming;
    try {
        incoming.push_back(ctx);
        if (!context_queue_.tryPush(std::shared_ptr<Context>{ctx})) {
            std::clog << "[Scheduler] Context rejected; dropping frame: " << ctx->data().id << '\n';
            return;
        }
    } catch (...) {
        std::clog << "[Scheduler] Context submission failed: " << ctx->data().id << '\n';
        return;
    }

    try {
        if (!ctx->initializeTask() || ctx->finished())
            return;
    } catch (...) {
        // 初始化异常时由 Context 通知已经开始等待的 Sink。
        std::clog << "[Scheduler] Context initialization failed: " << ctx->data().id << '\n';
        return;
    }

    std::unique_lock lock(mutex_);
    active_contexts_.splice(active_contexts_.end(), incoming);
    dispatchTasks(lock);
}

// =============================================================================================
// 任务派发
// =============================================================================================

void
Scheduler::Impl::dispatchTasks(std::unique_lock<std::mutex>& lock)
{
    // 同一时刻只允许一个线程执行调度策略，其他线程登记事件后请求重新扫描。
    if (dispatching_) {
        reschedule_ = true;
        return;
    }
    dispatching_ = true;

    ActiveContexts contexts;
    do {
        reschedule_ = false;
        // 调度期间新登记的帧留在 active_contexts_，下一轮按登记顺序追加。
        contexts.splice(contexts.end(), active_contexts_);
        lock.unlock();
        contexts.remove_if([](const auto& ctx) { return ctx->finished(); });
        lock.lock();
        if (contexts.empty())
            continue;

        bool busy = false;
        for (auto& device : devices_) {
            if (device.item.ctx) {
                busy = true;
                continue;
            }

            // 用户策略、接受和取消回调均不持调度锁，回调可能为其他设备派生任务。
            lock.unlock();
            const bool changed = dispatchTask(contexts, device);
            lock.lock();
            if (changed)
                reschedule_ = true;
        }

        // 输入排空且无在途任务时，若策略始终不选取任务，不能让 Sink 永久等待。
        if (input_closed_ && !busy && !reschedule_) {
            lock.unlock();
            bool changed = false;
            for (const auto& ctx : contexts) {
                const auto count = ctx->amount();
                for (TaskId id = 0; id < count; ++id) {
                    if (ctx->getState(id) != TaskState::Pending)
                        continue;
                    if (ctx->cancelTask(id) || ctx->getState(id) == TaskState::Failed)
                        changed = true;
                }
            }
            lock.lock();
            // 取消可能产生补偿任务，只有状态改变时才重新扫描。
            if (changed)
                reschedule_ = true;
        }
    } while (reschedule_);

    active_contexts_.swap(contexts);
    dispatching_ = false;
}

bool
Scheduler::Impl::dispatchTask(const ActiveContexts& contexts, Device& device)
{
    std::optional<WorkItem> selected;
    try {
        selected = policy_(contexts, device.type);
    } catch (...) {
        std::clog << "[Scheduler] Schedule policy failed\n";
        return false;
    }
    if (!selected)
        return false;

    // 策略只负责选择，派发前校验上下文、任务编号、设备和就绪状态。
    const auto& item = *selected;
    const auto& ctx = item.ctx;
    const auto id = item.taskid;
    if (!ctx || std::find(contexts.begin(), contexts.end(), ctx) == contexts.end() ||
        id >= ctx->amount() || ctx->getTask(id).device != device.type ||
        ctx->getState(id) != TaskState::Pending) {
        std::clog << "[Scheduler] Invalid task selected\n";
        return false;
    }

    if (!ctx->acceptTask(id))
        return ctx->getState(id) == TaskState::Failed;

    {
        // 入队后可能立即收到执行回调，占用名额与提交队列必须同步。
        std::lock_guard guard(mutex_);
        device.item = item;
        try {
            if (device.queue.tryPush(WorkItem{item}))
                return true;
        } catch (...) {
            std::clog << "[Scheduler] Task submission failed\n";
        }
        device.item = {};
    }

    // 未启用的设备由 Pipeline 提前关闭队列。取消产生的后继由下一轮派发。
    ctx->cancelTask(id);
    return true;
}

// =============================================================================================
// 任务执行事件回调
// =============================================================================================

Scheduler::Impl::Device*
Scheduler::Impl::findDeviceLocked(const WorkItem& item)
{
    if (!item.ctx)
        return nullptr;

    // 不同帧的任务编号可以相同，延迟或重复回调不能释放其他任务占用的名额。
    for (auto& device : devices_) {
        if (!device.handling && device.item.ctx == item.ctx && device.item.taskid == item.taskid)
            return &device;
    }
    return nullptr;
}

bool
Scheduler::onTaskStarted(const WorkItem& item)
{
    std::unique_lock lock(impl_->mutex_);
    auto* device = impl_->findDeviceLocked(item);
    if (!device || item.ctx->getState(item.taskid) != TaskState::Accepted)
        return false;

    device->handling = true;
    lock.unlock();
    const bool started = item.ctx->startTask(item.taskid);
    lock.lock();
    device->handling = false;
    if (!started)
        device->item = {};

    // 开始回调可能派生其他设备的任务，也可能因异常提前结算。
    impl_->dispatchTasks(lock);
    return started;
}

void
Scheduler::onTaskFinished(const WorkItem& item, Result result)
{
    std::unique_lock lock(impl_->mutex_);
    auto* device = impl_->findDeviceLocked(item);
    if (!device)
        return;

    // 先完成状态转换和后继登记，再释放名额，避免后续帧抢先占用设备。
    device->handling = true;
    lock.unlock();
    if (result.success())
        item.ctx->completeTask(item.taskid, std::move(result));
    else
        item.ctx->failTask(item.taskid, std::move(result));
    lock.lock();
    device->handling = false;
    device->item = {};
    impl_->dispatchTasks(lock);
}

} // namespace vvision
