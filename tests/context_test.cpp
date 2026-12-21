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

void
testEmpty()
{
    Context ctx(Frame{});
    check(ctx.finishInitialization() == 0);
    ctx.waitFinished();
    check(!ctx.addTask(TaskDevice::CPU, TaskType::Mock, MkParams{}));
}

void
testState()
{
    Context ctx(Frame{});
    using S = TaskState;

    for (int i = 0; i < 3; ++i)
        check(ctx.addTask(TaskDevice::CPU, TaskType::Mock, MkParams{}));

    check(ctx.finishInitialization() == 3);
    check(!ctx.updateState(3, S::Accepted));
    check(!ctx.finishTask(0, Result{}));
    check(ctx.updateState(0, S::Accepted));
    check(ctx.updateState(0, S::Running));
    check(!ctx.updateState(0, S::Accepted));
    check(!ctx.updateState(0, S::Completed));
    check(ctx.updateState(1, S::Cancelled));
    check(!ctx.updateState(1, S::Cancelled));
    check(ctx.updateState(2, S::Accepted));
    check(ctx.updateState(2, S::Cancelled));

    auto error = std::make_exception_ptr(std::runtime_error("execute"));
    check(ctx.finishTask(0, Result{EpOutput{}, error}));
    ctx.waitFinished();
    check(ctx.getState(0) == S::Failed);
    check(ctx.getResult(0).error == error);
    check(!ctx.finishTask(0, Result{MkOutput{true}, nullptr}));
}

void
testConcurrentFinish()
{
    Context ctx(Frame{});
    for (int i = 0; i < 2; ++i)
        check(ctx.addTask(TaskDevice::CPU, TaskType::Mock, MkParams{}));

    check(ctx.finishInitialization() == 2);
    check(ctx.updateState(0, TaskState::Accepted));
    check(ctx.updateState(1, TaskState::Accepted));

    // 同时完成两个分支，每个分支只能领取自己登记的两个后继
    const std::vector<Task> tasks(2, Task{TaskDevice::CPU, TaskType::Mock, MkParams{}});
    auto finish = [&](TaskId id) {
        TaskId first;
        check(ctx.finishTask(id, Result{MkOutput{true}, nullptr}, tasks, &first));
        return first;
    };

    auto wait = std::async(std::launch::async, [&] { ctx.waitFinished(); });
    auto a = std::async(std::launch::async, finish, 0);
    auto b = std::async(std::launch::async, finish, 1);
    const auto first = a.get();
    const auto second = b.get();

    check((first == 2 && second == 4) || (first == 4 && second == 2));
    check(!ctx.finishTask(0, Result{}, tasks));
    check(ctx.getResult(0).success());
    check(ctx.amount() == 6);

    for (TaskId id = 2; id < 5; ++id)
        check(ctx.updateState(id, TaskState::Cancelled));

    check(wait.wait_for(std::chrono::milliseconds(1)) == std::future_status::timeout);
    check(ctx.updateState(5, TaskState::Accepted));
    check(ctx.finishTask(5, Result{MkOutput{true}, nullptr}));
    wait.get();
}

} // namespace

int main()
{
    testEmpty();
    testState();
    testConcurrentFinish();
}
