#include "core/context.hpp"

#include <chrono>
#include <future>
#include <stdexcept>

using namespace vvision;

namespace {

void check(bool ok)
{
    if (!ok)
        throw std::logic_error("Context test failed");
}

class TestGraph final : public TaskGraph {
public:
    explicit TestGraph(std::size_t count) : count_(count) {}

private:
    TaskList onInitialize(const Frame&) const override
    {
        return TaskList(count_, Task{TaskDevice::CPU, TaskType::Mock, MkParams{}});
    }

    TaskList onCompleted(const Frame&, const Task& task, const Result&) const override
    {
        if (task.device != TaskDevice::CPU)
            return {};
        return TaskList(2, Task{TaskDevice::NPU, TaskType::Mock, MkParams{}});
    }

    std::size_t count_;
};

void
testEmpty()
{
    Context ctx(Frame{}, std::make_unique<TestGraph>(0));
    check(ctx.initialize().empty());
    ctx.waitFinished();
    check(ctx.finished() && ctx.initialize().empty());
}

void
testState()
{
    Context ctx(Frame{}, std::make_unique<TestGraph>(3));
    using S = TaskState;

    check(ctx.initialize() == TaskIds{0, 1, 2});
    check(!ctx.acceptTask(3));
    check(ctx.finishTask(0, Result{}).empty() && ctx.getState(0) == S::Pending);
    check(ctx.acceptTask(0));
    check(ctx.startTask(0));
    check(!ctx.acceptTask(0));
    ctx.cancelTask(0);
    check(ctx.getState(0) == S::Running);
    ctx.cancelTask(1);
    ctx.cancelTask(1);
    check(ctx.getState(1) == S::Cancelled && !ctx.acceptTask(1));
    check(ctx.acceptTask(2));
    ctx.cancelTask(2);
    check(ctx.getState(2) == S::Cancelled && !ctx.finished());

    auto error = std::make_exception_ptr(std::runtime_error("execute"));
    check(ctx.finishTask(0, Result{EpOutput{}, error}).empty());
    ctx.waitFinished();
    check(ctx.getState(0) == S::Failed);
    check(ctx.getResult(0).error == error);
    check(ctx.finishTask(0, Result{MkOutput{true}, nullptr}).empty());
}

void
testConcurrentFinish()
{
    Context ctx(Frame{}, std::make_unique<TestGraph>(2));
    check(ctx.initialize() == TaskIds{0, 1});
    check(ctx.acceptTask(0));
    check(ctx.acceptTask(1));

    // 同时完成两个分支，每个分支只能领取自己登记的两个后继
    auto finish = [&](TaskId id) {
        return ctx.finishTask(id, Result{MkOutput{true}, nullptr});
    };

    auto wait = std::async(std::launch::async, [&] { ctx.waitFinished(); });
    auto a = std::async(std::launch::async, finish, 0);
    auto b = std::async(std::launch::async, finish, 1);
    const auto first = a.get();
    const auto second = b.get();

    check((first == TaskIds{2, 3} && second == TaskIds{4, 5}) ||
          (first == TaskIds{4, 5} && second == TaskIds{2, 3}));
    check(ctx.finishTask(0, Result{}).empty());
    check(ctx.getResult(0).success());
    check(ctx.amount() == 6);

    for (TaskId id = 2; id < 5; ++id)
        ctx.cancelTask(id);

    check(wait.wait_for(std::chrono::milliseconds(1)) == std::future_status::timeout);
    check(ctx.acceptTask(5));
    check(ctx.finishTask(5, Result{MkOutput{true}, nullptr}).empty());
    wait.get();
    check(ctx.getState(5) == TaskState::Completed);
}

} // namespace

int main()
{
    testEmpty();
    testState();
    testConcurrentFinish();
}
