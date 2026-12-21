#include "vision/scheduler_fifo.hpp"

#include <stdexcept>

using namespace vvision;

namespace {

void check(bool ok)
{
    if (!ok)
        throw std::logic_error("Scheduler test failed");
}

class TestGraph final : public TaskGraph {
private:
    TaskList onInitialize(const Frame& frame) const override
    {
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
};

void
testDispatch()
{
    BQueue<Frame> data(3);
    BQueue<std::shared_ptr<Context>> contexts(2);
    BQueue<WorkItem> cpu(2), npu(1), gpu(2);
    npu.close();
    FIFOScheduler scheduler(data, contexts, cpu, npu, gpu,
                            [] { return std::make_unique<TestGraph>(); });

    // 第一帧初始化异常，第二帧正常登记，第三帧因登记队列已满而丢弃
    for (FrameId id = 0; id < 3; ++id) {
        Frame frame;
        frame.id = id;
        check(data.tryPush(std::move(frame)));
    }
    data.close();
    scheduler.run();
    check(contexts.size() == 2);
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
    scheduler.onTaskFinished(last, Result{MkOutput{true}, nullptr});
    second->waitFinished();
    check(second->amount() == 3 && second->getState(2) == TaskState::Completed);
}

} // namespace

int main()
{
    testDispatch();
}
