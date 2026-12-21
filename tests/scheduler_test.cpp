#include "vision/scheduler_fifo.hpp"

#include <future>
#include <stdexcept>
#include <thread>
#include <utility>

using namespace vvision;

namespace {

void check(bool ok)
{
    if (!ok)
        throw std::logic_error("Scheduler test failed");
}

void enqueue(BQueue<Frame>& data, FrameId id)
{
    Frame frame;
    frame.id = id;
    check(data.tryPush(std::move(frame)));
}

Result success()
{
    return {MkOutput{true}, nullptr};
}

class TestGraph final : public TaskGraph {
public:
    explicit TestGraph(int& initialized) : initialized_(initialized) {}

private:
    TaskList onInitialize(const Frame& frame) const override
    {
        ++initialized_;
        if (frame.id == 0)
            throw std::runtime_error("Initialization failed");
        return {{TaskDevice::NPU, TaskType::Mock, MkParams{}}};
    }

    TaskList onCompleted(const Frame&, const Task&, const Result&) const override
    {
        return {};
    }

    TaskList onCancelled(const Frame&, const Task& task) const override
    {
        if (task.device == TaskDevice::NPU)
            return {{TaskDevice::CPU, TaskType::Mock, MkParams{}}};
        return {};
    }

    TaskList onFailed(const Frame&, const Task& task, const Result&) const override
    {
        if (task.device == TaskDevice::CPU)
            return {{TaskDevice::GPU, TaskType::Mock, MkParams{}}};
        return {};
    }

    int& initialized_;
};

void
testDispatch()
{
    BQueue<Frame> data(3);
    BQueue<std::shared_ptr<Context>> contexts(2);
    BQueue<WorkItem> cpu(2), npu(1), gpu(2);
    npu.close();
    int initialized = 0;
    FIFOScheduler scheduler(data, contexts, cpu, npu, gpu,
                            [&] { return std::make_unique<TestGraph>(initialized); });

    // 第一帧初始化异常，第二帧正常登记，第三帧因登记队列已满而丢弃
    for (FrameId id = 0; id < 3; ++id)
        enqueue(data, id);
    data.close();
    scheduler.run();
    check(contexts.size() == 2 && initialized == 2);
    auto first = contexts.tryPop().value();
    auto second = contexts.tryPop().value();
    first->waitFinished();
    check(first->amount() == 0 && second->data().id == 1);

    // NPU 拒收后，由图创建 CPU 后继任务
    check(cpu.size() == 1 && npu.size() == 0);
    auto item = cpu.tryPop().value();
    check(item.ctx == second && item.taskid == 1);
    check(second->getState(0) == TaskState::Cancelled);
    check(second->getState(1) == TaskState::Accepted);

    // CPU 执行失败后，重复回调不能再次派发 GPU 任务
    scheduler.onTaskFinished(item, Result{});
    scheduler.onTaskFinished(item, Result{});
    check(second->getState(1) == TaskState::Failed);
    check(gpu.size() == 1 && !second->finished());
    auto last = gpu.tryPop().value();
    scheduler.onTaskFinished(last, success());
    second->waitFinished();
    check(second->amount() == 3 && second->getState(2) == TaskState::Completed);
    check(cpu.size() == 0 && gpu.size() == 0);
}

class OrderGraph final : public TaskGraph {
public:
    OrderGraph(std::promise<void>& entered, std::shared_future<void> resume)
        : entered_(entered), resume_(std::move(resume)) {}

private:
    TaskList onInitialize(const Frame& frame) const override
    {
        if (frame.id == 9)
            return {cpu_};                                              // A
        return {cpu_, cpu_,                                             // C、D
                {TaskDevice::NPU, TaskType::Mock, MkParams{}},
                {TaskDevice::GPU, TaskType::Mock, MkParams{}}};
    }

    TaskList onCompleted(const Frame& frame, const Task& task, const Result&) const override
    {
        if (frame.id == 9 && amount() == 1) {
            entered_.set_value();
            resume_.wait();
            return {cpu_};                                              // B
        }
        if (task.device != TaskDevice::CPU)
            return {cpu_};
        return {};
    }

    const Task cpu_{TaskDevice::CPU, TaskType::Mock, MkParams{}};
    std::promise<void>& entered_;
    std::shared_future<void> resume_;
};

void
testFramePriority()
{
    BQueue<Frame> data(2);
    BQueue<std::shared_ptr<Context>> contexts(2);
    BQueue<WorkItem> cpu(4), npu(1), gpu(1);
    std::promise<void> entered, resume;
    auto settling = entered.get_future();
    auto ready = resume.get_future().share();
    FIFOScheduler scheduler(data, contexts, cpu, npu, gpu,
                            [&] { return std::make_unique<OrderGraph>(entered, ready); });

    // 登记顺序与帧编号相反；输入线程已退出，Sink 也已取走两个 Context。
    enqueue(data, 9);
    enqueue(data, 1);
    data.close();
    scheduler.run();
    auto first = contexts.tryPop().value();
    auto second = contexts.tryPop().value();
    check(first->data().id == 9 && second->data().id == 1);
    check(cpu.size() == 1 && npu.size() == 1 && gpu.size() == 1);
    auto a = cpu.tryPop().value();
    auto n = npu.tryPop().value();
    auto g = gpu.tryPop().value();
    check(a.ctx == first && a.taskid == 0 && first->startTask(0));
    check(n.ctx == second && n.taskid == 2 && g.ctx == second && g.taskid == 3);
    check(second->getState(0) == TaskState::Pending && second->getState(1) == TaskState::Pending);

    // A 的钩子未返回时，重复、错误回调不能释放 CPU；其他设备仍可并发结算。
    std::thread worker([&] { scheduler.onTaskFinished(a, success()); });
    settling.wait();
    scheduler.onTaskFinished(a, Result{});
    scheduler.onTaskFinished({0, second}, success());
    scheduler.onTaskFinished({99, first}, success());
    std::thread other([&] { scheduler.onTaskFinished(n, success()); });
    scheduler.onTaskFinished(g, success());
    other.join();
    const bool busy = cpu.size() == 0 && first->getState(0) == TaskState::Running &&
                      second->amount() == 6 && second->getState(4) == TaskState::Pending &&
                      second->getState(5) == TaskState::Pending;
    resume.set_value();
    worker.join();
    check(busy);

    // 虽然后帧的 C 已经等待，A 派生的 B 仍优先。延迟回调不能释放 B 或同编号的 C。
    check(cpu.size() == 1 && second->getState(0) == TaskState::Pending);
    auto b = cpu.tryPop().value();
    check(b.ctx == first && b.taskid == 1);
    scheduler.onTaskFinished(a, success());
    check(cpu.size() == 0 && first->getState(1) == TaskState::Accepted);
    scheduler.onTaskFinished(b, success());
    first->waitFinished();
    scheduler.onTaskFinished(a, Result{});
    check(second->getState(0) == TaskState::Accepted && second->getState(1) == TaskState::Pending);
    std::weak_ptr<Context> completed = first;
    a.ctx.reset();
    b.ctx.reset();
    first.reset();
    check(completed.expired());

    // 同帧 CPU 按任务编号逐个出队，包括并发结算产生的两个后继。
    for (TaskId id : {0, 1, 4, 5}) {
        check(cpu.size() == 1);
        auto item = cpu.tryPop().value();
        check(item.ctx == second && item.taskid == id);
        scheduler.onTaskFinished(item, success());
        scheduler.onTaskFinished(item, Result{});
    }
    second->waitFinished();
    for (TaskId id = 0; id < second->amount(); ++id)
        check(second->getState(id) == TaskState::Completed);
    check(cpu.size() == 0 && npu.size() == 0 && gpu.size() == 0);
}

// 只注入提交异常，验证 Core 对拒收和抛异常采用同一条取消、补偿路径。
class ThrowingScheduler final : public IScheduler {
public:
    using IScheduler::IScheduler;

private:
    WorkItem selectTask(const ActiveContexts& contexts, TaskDevice device) const override
    {
        if (contexts.empty())
            return {};
        const auto& ctx = contexts.front();
        const auto id = ctx->amount() - 1;
        if (ctx->getState(id) == TaskState::Pending && ctx->getTask(id).device == device)
            return {id, ctx};
        return {};
    }

    bool dispatchTask(WorkItem) override
    {
        throw std::runtime_error("Submission failed");
    }
};

void
testExceptions()
{
    BQueue<Frame> data(2);
    BQueue<std::shared_ptr<Context>> contexts(1);
    int created = 0, initialized = 0;
    ThrowingScheduler scheduler(data, contexts, [&] {
        if (++created == 1)
            throw std::runtime_error("Graph setup failed");
        return std::make_unique<TestGraph>(initialized);
    });
    enqueue(data, 1);
    enqueue(data, 2);
    data.close();
    scheduler.run();
    auto ctx = contexts.tryPop().value();
    ctx->waitFinished();
    check(initialized == 1 && ctx->data().id == 2 && ctx->amount() == 2);
    check(ctx->getState(0) == TaskState::Cancelled && ctx->getState(1) == TaskState::Cancelled);
}

} // namespace

int main()
{
    testDispatch();
    testFramePriority();
    testExceptions();
}
