#include "config.hpp"

#include "algorithm/mock.hpp"
#include "common/bqueue.hpp"
#include "common/types.hpp"
#include "executor/executor_cpu.hpp"
#include "executor/executor_gpu.hpp"
#include "executor/executor_npu.hpp"
#include "framework/pipeline.hpp"
#include "framework/scheduling.hpp"
#include "framework/task.hpp"
#include "io/console_sink.hpp"
#include "workflow/fifo_policy.hpp"
#include "workflow/mock_graph.hpp"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <iostream>
#include <memory>
#include <thread>
#include <utility>

using namespace vvision;
using namespace std::chrono;

namespace {

// =============================================================================================
// 流水线组件装配
// =============================================================================================

template <class DeviceExecutor>
std::unique_ptr<Executor>
makeExecutorWithMock(BQueue<WorkItem>& queue, Executor::StartCallback start,
                     Executor::FinishCallback finish)
{
    auto executor = std::make_unique<DeviceExecutor>(queue, std::move(start), std::move(finish));
    executor->registerAlgorithm(std::make_unique<MockAlgorithm>());
    return executor;
}

Pipeline::Config
makePipelineConfig(const DemoConfig& config, ConsoleSink::Stats& stats)
{
    Pipeline::Config pipeline;
    pipeline.input_capacity = config.pipeline.input_capacity;
    pipeline.context_capacity = config.pipeline.context_capacity;
    pipeline.device_capacity = config.pipeline.device_capacity;

    const auto graph = std::make_shared<const MockGraph>(config.graph);
    pipeline.policy = fifoPolicy;
    pipeline.callbacks_factory = makeMockCallbacksFactory(graph);

    pipeline.sink = [graph, options = config.output, &stats](auto& queue) {
        ConsoleSink::Config output;
        output.per_frame = options.per_frame;
        output.per_task = options.per_task;
        output.task_name = [graph](const Frame&, const Task& task) {
            return graph->taskName(task);
        };
        return std::make_unique<ConsoleSink>(queue, std::move(output), stats);
    };

    if (config.executors.cpu)
        pipeline.cpu = makeExecutorWithMock<CpuExecutor>;
    if (config.executors.npu)
        pipeline.npu = makeExecutorWithMock<NpuExecutor>;
    if (config.executors.gpu)
        pipeline.gpu = makeExecutorWithMock<GpuExecutor>;

    return pipeline;
}

} // namespace

// =============================================================================================
// 手动生成虚拟帧，提交到流水线
// =============================================================================================

int main(int argc, char** argv)
{
    if (argc > 2) {
        std::cerr << "Usage: pipeline_demo [config.yaml]\n";
        return 1;
    }

    try {
        const auto config = loadConfig(argc == 2 ? argv[1] : "config.yaml");
        const auto& input = config.input;
        ConsoleSink::Stats stats;
        Pipeline pipeline(makePipelineConfig(config, stats));

        pipeline.start();
        std::size_t submitted = 0;
        const auto start = Clock::now();

        for (std::uint32_t i = 0; i < input.count; ++i) {
            const auto pts = microseconds(i * 1'000'000LL / input.fps);
            if (input.realtime)
                std::this_thread::sleep_until(start + pts);

            Frame frame;
            frame.id = input.first_id + i;
            frame.source_id = input.source_id;
            frame.sequence = frame.id;
            frame.pts_us = pts.count();
            frame.capture_time = Clock::now();
            frame.image = cv::Mat(input.height, input.width, CV_8UC3, input.bgr);

            if (pipeline.submitFrame(std::move(frame)))
                ++submitted;
        }

        pipeline.waitAll();

        if (config.output.summary) {
            std::cout << "[summary] input=" << input.count << " submitted=" << submitted
                      << " rejected=" << input.count - submitted << " output=" << stats.frames
                      << " missing=" << submitted - stats.frames << " completed=" << stats.completed
                      << " failed=" << stats.failed << " cancelled=" << stats.cancelled << '\n';
        }
    } catch (const std::exception& e) {
        std::cerr << "[pipeline_demo] " << e.what() << '\n';
        return 1;
    }
    return 0;
}
