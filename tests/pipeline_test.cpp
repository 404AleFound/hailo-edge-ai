#include "vision/pipeline.hpp"
#include "vision/executor_cpu.hpp"
#include "vision/executor_npu.hpp"

#include <stdexcept>
#include <utility>
#include <vector>

using namespace vvision;

namespace {
void check(bool ok)
{
    if (!ok)
        throw std::logic_error("Pipeline test failed");
}

Frame frame(FrameId id)
{
    Frame f;
    f.id = id;
    f.image = cv::Mat::zeros(32, 32, CV_8UC3);
    return f;
}

struct Source final : ISource {
    using ISource::ISource;
    int count = 0;
    std::optional<Frame> read() override
    {
        if (count == 3)
            return std::nullopt;
        return frame(++count);
    }
};

struct BrokenSource final : ISource {
    using ISource::ISource;
    std::optional<Frame> read() override { throw std::runtime_error("read"); }
};

struct Algorithm final : IAlgorithm {
    explicit Algorithm(TaskType type) : type_(type) {}
    TaskType taskType() const override { return type_; }

    TaskOutput run(const Frame& input, const TaskParams&) override
    {
        check(input.width() == 32 && input.height() == 32);
        switch (type_) {
        case TaskType::VehicleDetection:
            return VdOutput{{1}, {{0, 0, 24, 24}}, {0.9f}};
        case TaskType::PlateDetection:
            return PdOutput{{4, 4, 8, 8}, 0.9f};
        case TaskType::PlateOcr:
            return PoOutput{"test", 0.9f};
        case TaskType::VehicleTracking:
            return VtOutput{};
        case TaskType::VehicleClassification:
            return VcOutput{};
        default:
            throw std::logic_error("Unexpected task");
        }
    }

    TaskType type_;
};

struct Sink final : ISink {
    std::vector<FrameId>& seen;
    bool cancelled;
    Sink(ContextQueue& q, std::vector<FrameId>& ids, bool disabled)
        : ISink(q), seen(ids), cancelled(disabled) {}
    void waitFinished(Context& ctx) override { ctx.waitFinished(); }
    void consume(const Context& ctx) override
    {
        const auto count = ctx.amount();
        check(count == (cancelled ? 1 : 5));
        for (TaskId id = 0; id < count; ++id) {
            check(ctx.getState(id) == (cancelled ? TaskState::Cancelled : TaskState::Completed));
            if (!cancelled)
                check(ctx.getResult(id).success());
        }
        if (!cancelled)
            check(ctx.getTask(count - 1).type == TaskType::PlateOcr);
        seen.push_back(ctx.data().id);
    }
};
} // namespace

int main()
{
    std::vector<FrameId> seen;
    Pipeline::Config config;
    config.sink = [&](auto& q) { return std::make_unique<Sink>(q, seen, true); };
    {
        Pipeline p(config);
        check(!p.submitFrame(frame(1)));
        p.start();
        check(!p.submitFrame(Frame{}));
        check(p.submitFrame(frame(1)));
        p.shutdown();
        p.shutdown();
        check(!p.submitFrame(frame(2)) && seen == std::vector<FrameId>{1});
    }
    seen.clear();
    config.sink = [&](auto& q) { return std::make_unique<Sink>(q, seen, false); };
    config.cpu = [](auto& q, auto finish) {
        CPUExecutor::Config cpu{std::make_unique<Algorithm>(TaskType::VehicleTracking)};
        return std::make_unique<CPUExecutor>(q, std::move(finish), std::move(cpu));
    };
    config.npu = [](auto& q, auto finish) {
        NPUExecutor::Config npu;
        for (auto type : {TaskType::VehicleDetection, TaskType::VehicleClassification,
                          TaskType::PlateDetection, TaskType::PlateOcr})
            npu.algorithms.push_back(std::make_unique<Algorithm>(type));
        return std::make_unique<NPUExecutor>(q, std::move(finish), std::move(npu));
    };
    {
        auto wrong = config;
        wrong.cpu = config.npu;
        try {
            Pipeline p(wrong);
            check(false);
        } catch (const std::invalid_argument&) {}
    }
    {
        Pipeline p(config);
        p.start();
        check(p.submitFrame(frame(10)));
        // 立即结束输入，已接收的任务仍须派生并完成 OCR。
        p.waitAll();
        check(seen == std::vector<FrameId>{10});
    }
    seen.clear();
    config.source = [](auto& q) { return std::make_unique<Source>(q); };
    {
        Pipeline p(config);
        p.start();
        check(!p.submitFrame(frame(4)));
        p.waitAll();
        check(seen == std::vector<FrameId>({1, 2, 3}));
    }
    config.source = [](auto& q) { return std::make_unique<BrokenSource>(q); };
    Pipeline p(config);
    p.start();
    try {
        p.waitAll();
        check(false);
    } catch (const std::runtime_error& e) {
        check(std::string(e.what()) == "read");
    }
    p.shutdown();
}
