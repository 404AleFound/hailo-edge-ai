#include "algorithm/mock.hpp"
#include "vision/executor_cpu.hpp"
#include "vision/executor_gpu.hpp"
#include "vision/executor_npu.hpp"
#include "vision/pipeline.hpp"

#include <array>
#include <chrono>
#include <cstdint>
#include <exception>
#include <future>
#include <iostream>
#include <limits>
#include <memory>
#include <optional>
#include <stdexcept>
#include <string_view>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

using namespace vvision;
using namespace std::chrono;

namespace {

void check(bool ok, const char* message)
{
    if (!ok)
        throw std::logic_error(message);
}

// =============================================================================================
// 合成输入和每帧的模拟任务图
// =============================================================================================

class Source final : public ISource {
public:
    Source(BQueue<Frame>& queue, std::size_t count, bool realtime)
        : ISource(queue), count_(count), realtime_(realtime) {}

private:
    std::optional<Frame> read() override
    {
        if (next_ == count_)
            return std::nullopt;

        const auto pts = microseconds(next_ * 1000000 / 30);
        if (realtime_)
            std::this_thread::sleep_until(start_ + pts);
        Frame frame;
        frame.id = ++next_;
        frame.sequence = frame.id;
        frame.pts_us = pts.count();
        frame.capture_time = Clock::now();
        frame.image = cv::Mat::zeros(480, 640, CV_8UC3);
        return frame;
    }

    const std::size_t count_;
    const bool realtime_;
    const TimePoint start_{Clock::now()};
    FrameId next_{};
};

enum class Mode { Demo, Smoke, Errors, Order };
enum Stage : std::size_t { Root, CpuBranch, GpuBranch, NpuBranch, CpuLeaf, StageCount };
constexpr TaskDevice devices[] = {TaskDevice::NPU, TaskDevice::CPU, TaskDevice::GPU,
                                  TaskDevice::NPU, TaskDevice::CPU};
constexpr std::uint64_t delays[] = {30, 5, 15, 20, 10};

std::uint64_t seed(FrameId frame, std::size_t stage)
{
    return frame * StageCount + stage;
}

class MockGraph final : public TaskGraph {
public:
    explicit MockGraph(Mode mode) : mode_(mode) {}

private:
    Task node(FrameId frame, Stage stage) const
    {
        const auto ms = mode_ == Mode::Demo ? delays[stage] : 1;
        MkParams params{seed(frame, stage), ms, ms, 0};
        if (mode_ == Mode::Errors) {
            if (frame == 1 && stage == NpuBranch)
                params.f_rate = 1;
            if (frame == 2 && stage == CpuBranch)
                ++params.min_delay_ms;
        }
        if (mode_ == Mode::Order && frame == 2 && stage == Root)
            params.f_rate = 1;
        return {devices[stage], TaskType::Mock, params};
    }

    TaskList onInitialize(const Frame& frame) const override
    {
        return {node(frame.id, Root)};
    }

    TaskList onCompleted(const Frame& frame, const Task& task, const Result&) const override
    {
        // 同一设备有多个阶段，只有根和 NPU 分支能派生后继。
        const auto key = std::get<MkParams>(task.params).seed;
        if (key == seed(frame.id, Root))
            return {node(frame.id, CpuBranch), node(frame.id, GpuBranch), node(frame.id, NpuBranch)};
        if (key == seed(frame.id, NpuBranch))
            return {node(frame.id, CpuLeaf)};
        return {};
    }

    const Mode mode_;
};

// =============================================================================================
// 按输入顺序验收终态、任务派生和设备结果
// =============================================================================================

struct FrameStats {
    std::size_t completed{}, failed{}, cancelled{};
    std::array<TaskState, StageCount> states{};
    std::exception_ptr error;
    Clock::duration latency{};
};

class Sink final : public ISink {
public:
    Sink(ContextQueue& queue, std::vector<FrameStats>& frames) : ISink(queue), frames_(frames) {}

private:
    void waitFinished(Context& ctx) override { ctx.waitFinished(); }

    void consume(const Context& ctx) override
    {
        const auto& frame = ctx.data();
        check(frame.id == frames_.size() + 1 && frame.sequence == frame.id, "Out-of-order frame");
        check(frame.width() == 640 && frame.height() == 480, "Unexpected frame size");
        const auto count = ctx.amount();
        check(ctx.finished() && (count == 1 || count == 4 || count == 5), "Incomplete graph");

        FrameStats stats;
        stats.latency = Clock::now() - frame.capture_time;
        for (TaskId id = 0; id < count; ++id) {
            const auto& task = ctx.getTask(id);
            check(task.type == TaskType::Mock && task.device == devices[id], "Wrong task device");
            check(std::get<MkParams>(task.params).seed == seed(frame.id, id), "Wrong stage");
            const auto state = ctx.getState(id);
            stats.states[id] = state;
            if (state == TaskState::Cancelled) {
                ++stats.cancelled;
                continue; // 取消的任务没有 Result。
            }
            const auto& result = ctx.getResult(id);
            if (state == TaskState::Completed) {
                check(result.success() && std::get<MkOutput>(result.output).Success, "Bad mock output");
                ++stats.completed;
            } else {
                check(state == TaskState::Failed && std::holds_alternative<EpOutput>(result.output),
                      "Missing failure output");
                stats.error = result.error;
                ++stats.failed;
            }
        }
        check((count > 1) == (stats.states[Root] == TaskState::Completed) &&
              (count == 5) == (stats.states[NpuBranch] == TaskState::Completed), "Bad successors");
        frames_.push_back(stats);
    }

    std::vector<FrameStats>& frames_;
};

Pipeline::Config
makeConfig(Mode mode, std::size_t count, std::vector<FrameStats>& frames)
{
    Pipeline::Config config;
    // 输入和输出容纳整批帧；每台设备只有一个在途任务，队列容量 1 即可。
    config.input_capacity = config.context_capacity = count;
    config.device_capacity = 1;
    config.source = [=](auto& q) { return std::make_unique<Source>(q, count, mode == Mode::Demo); };
    config.sink = [&](auto& q) { return std::make_unique<Sink>(q, frames); };
    config.graph_factory = [mode] { return std::make_unique<MockGraph>(mode); };
    config.cpu = [](auto& q, auto finish) { return std::make_unique<CPUExecutor>(q, std::move(finish)); };
    config.npu = [](auto& q, auto finish) { return std::make_unique<NPUExecutor>(q, std::move(finish)); };
    config.gpu = [](auto& q, auto finish) { return std::make_unique<GPUExecutor>(q, std::move(finish)); };
    return config;
}

void run(const Pipeline::Config& config)
{
    Pipeline pipeline(config);
    pipeline.start();
    pipeline.waitAll();
}

// =============================================================================================
// 手动模拟和快速冒烟测试
// =============================================================================================

void simulate(Mode mode)
{
    const std::size_t count = mode == Mode::Demo ? 100 : 6;
    std::vector<FrameStats> frames;
    const auto start = Clock::now();
    run(makeConfig(mode, count, frames));
    const auto elapsed = Clock::now() - start;
    check(frames.size() == count, "Lost frames at EOF");

    FrameStats total;
    for (const auto& frame : frames) {
        check(frame.completed == StageCount, "Not all mock stages completed");
        total.completed += frame.completed;
        total.failed += frame.failed;
        total.cancelled += frame.cancelled;
        total.latency += frame.latency;
    }
    std::cout << "frames=" << count << " Completed=" << total.completed << " Failed=" << total.failed
              << " Cancelled=" << total.cancelled << " elapsed_ms=" << duration_cast<milliseconds>(elapsed).count()
              << " mean_latency_ms=" << duration<double, std::milli>(total.latency).count() / count << '\n';
}

void testExecutorValidation()
{
    // 将异常输入与正常任务连续入队，检查每次取出都有对应的回调。
    auto ctx = std::make_shared<Context>(Frame{}, std::make_unique<MockGraph>(Mode::Smoke));
    ctx->initTask();
    check(ctx->acceptTask(Root), "Missing mock root");
    ctx->finishTask(Root, Result{MkOutput{true}, nullptr});

    BQueue<WorkItem> queue(4);
    check(queue.tryPush({Root, nullptr}), "Cannot enqueue missing context");
    check(queue.tryPush({ctx->amount(), ctx}), "Cannot enqueue invalid task ID");
    check(queue.tryPush({GpuBranch, ctx}), "Cannot enqueue mismatched device");
    check(queue.tryPush({CpuBranch, ctx}), "Cannot enqueue valid task");
    queue.close();

    std::vector<Result> results;
    CPUExecutor executor(queue, [&](const WorkItem&, Result result) {
        results.push_back(std::move(result));
    });
    executor.run();

    check(results.size() == 4 && results.back().success(), "Executor did not drain after an error");
    for (std::size_t i = 0; i < 3; ++i)
        check(!results[i].success() && results[i].error, "Invalid work item accepted");

    // 即使携带有效的 MkParams，其他类型的任务也不能当作 Mock 执行。
    try {
        MockAlgorithm{}.execute(Frame{}, {TaskDevice::CPU, TaskType::PlateOcr, MkParams{0, 0, 0, 0}});
        check(false, "Non-mock task accepted");
    } catch (const std::invalid_argument&) {}
}

void testErrors()
{
    testExecutorValidation();

    // 两次调用只检查一次等待的下界，不限定唤醒时刻或随机分布的具体实现。
    const MkParams seeded{42, 2, 4, 0.5f};
    const auto start = Clock::now();
    const auto first = mock(seeded);
    const auto second = mock(seeded);
    check(first.success() == second.success(), "Inconsistent mock result for the same seed");
    check(Clock::now() - start >= milliseconds(seeded.min_delay_ms), "Missing mock delay");

    for (auto params : {MkParams{0, 2, 1, 0}, MkParams{0, 0, UINT64_MAX, 0},
                        MkParams{0, 0, 0, -0.1f}, MkParams{0, 0, 0, 1.1f},
                        MkParams{0, 0, 0, std::numeric_limits<float>::quiet_NaN()}}) {
        try {
            mock(params);
            check(false, "Invalid parameters accepted");
        } catch (const std::invalid_argument&) {}
    }

    std::vector<FrameStats> frames;
    run(makeConfig(Mode::Errors, 3, frames));
    check(frames.size() == 3, "Lost frame after failure");
    check(frames[0].states[NpuBranch] == TaskState::Failed && frames[0].completed == 3 &&
          !frames[0].error, "Mock failure should prune the CPU leaf");
    check(frames[1].states[CpuBranch] == TaskState::Failed && frames[1].completed == 4 &&
          frames[1].error, "Missing executor exception");
    try {
        std::rethrow_exception(frames[1].error);
    } catch (const std::invalid_argument&) {}
    check(frames[2].completed == StageCount, "Executor stopped after exception");
}

void testCancel()
{
    // 暂不启动消费者，输入队列满时只丢弃新帧，不覆盖已入队的帧。
    BQueue<Frame> input(1);
    Source source(input, 2, false);
    source.run();
    auto first = input.tryPop();
    check(first && first->id == 1 && !input.tryPop(), "Full input queue lost the first frame");

    std::vector<FrameStats> frames;
    auto config = makeConfig(Mode::Smoke, 1, frames);
    config.gpu = {};
    run(config);
    check(frames.size() == 1 && frames[0].states[GpuBranch] == TaskState::Cancelled &&
          frames[0].completed == 4 && frames[0].cancelled == 1, "Disabled GPU affected other branches");

    frames.clear();
    config.npu = {};
    run(config);
    check(frames.size() == 1 && frames[0].states[Root] == TaskState::Cancelled &&
          frames[0].cancelled == 1, "Disabled NPU did not cancel the root");
}

void testOrder()
{
    std::vector<FrameStats> frames;
    auto config = makeConfig(Mode::Order, 2, frames);
    // 暂缓第一帧 CPU 和 GPU 的结算，验证此时 NPU 仍可完成第二帧，不靠 sleep 猜时序。
    std::promise<void> release, cpu, gpu;
    auto gate = release.get_future().share();
    auto cpuDone = cpu.get_future();
    auto gpuDone = gpu.get_future();
    std::promise<bool> second;
    auto done = second.get_future();
    config.cpu = [&](auto& q, auto finish) {
        return std::make_unique<CPUExecutor>(q, [&, gate, finish](const WorkItem& item, Result result) {
            if (item.taskid == CpuBranch) {
                cpu.set_value();
                gate.wait();
            }
            finish(item, std::move(result));
        });
    };
    config.gpu = [&](auto& q, auto finish) {
        return std::make_unique<GPUExecutor>(q, [&, gate, finish](const WorkItem& item, Result result) {
            gpu.set_value();
            gate.wait();
            finish(item, std::move(result));
        });
    };
    config.npu = [&](auto& q, auto finish) {
        return std::make_unique<NPUExecutor>(q, [&, finish](const WorkItem& item, Result result) {
            finish(item, std::move(result));
            if (item.ctx->data().id == 2 && item.taskid == Root)
                second.set_value(item.ctx->finished());
        });
    };

    Pipeline pipeline(config);
    pipeline.start();
    const auto deadline = Clock::now() + seconds(3);
    const bool reversed = cpuDone.wait_until(deadline) == std::future_status::ready &&
                          gpuDone.wait_until(deadline) == std::future_status::ready &&
                          done.wait_until(deadline) == std::future_status::ready && done.get();
    pipeline.requestStop();
    release.set_value();
    pipeline.waitAll();
    check(reversed && frames.size() == 2 && frames[0].completed == StageCount && frames[1].failed == 1 &&
          frames[1].states[Root] == TaskState::Failed, "Out-of-order completion did not drain in order");
}

} // namespace

int main(int argc, char** argv)
{
    try {
        const std::string_view option = argc == 2 ? argv[1] : "";
        if (argc == 1)
            simulate(Mode::Demo);
        else if (option == "--smoke")
            simulate(Mode::Smoke);
        else if (option == "--errors")
            testErrors();
        else if (option == "--cancel")
            testCancel();
        else if (option == "--order")
            testOrder();
        else
            throw std::invalid_argument("Usage: mock_pipeline [--smoke|--errors|--cancel|--order]");
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
