#include "demo_config.hpp"

#include "algorithm/mock.hpp"
#include "executor/executor_cpu.hpp"
#include "executor/executor_gpu.hpp"
#include "executor/executor_npu.hpp"
#include "framework/pipeline.hpp"
#include "io/sink_console.hpp"
#include "workflow/scheduler_fifo.hpp"

#include <chrono>
#include <exception>
#include <iostream>
#include <memory>
#include <optional>
#include <thread>
#include <utility>
#include <variant>

using namespace vvision;
using namespace std::chrono;

namespace {

// =============================================================================================
// 每帧的模拟任务图
// =============================================================================================

// 与 mock_pipeline 一样，每帧分配一段连续的随机种子。阶段编号与实际派发顺序无关。
std::uint64_t
firstSeed(const DemoConfig::Graph& graph, const Frame& frame)
{
    return graph.seed + frame.id * graph.tasks.size();
}

std::size_t
stageIndex(std::uint64_t first_seed, const Task& task)
{
    return std::get<MkParams>(task.params).seed - first_seed;
}

TaskList
tasksAfter(const DemoConfig::Graph& graph, std::uint64_t first_seed, std::optional<std::size_t> parent)
{
    TaskList tasks;
    for (std::size_t i = 0; i < graph.tasks.size(); ++i) {
        const auto& stage = graph.tasks[i];
        if (stage.after != parent)
            continue;

        MkParams params{first_seed + i, stage.min_ms, stage.max_ms, stage.fail_rate};
        tasks.push_back(Task{stage.device, TaskType::Mock, params});
    }
    return tasks;
}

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

    // 各帧共享只读配置，回调按值保存当前帧的起始种子。
    const auto graph = std::make_shared<const DemoConfig::Graph>(config.graph);
    pipeline.policy = fifoPolicy;
    pipeline.callbacks_factory = [graph](const Frame& frame) {
        const auto seed = firstSeed(*graph, frame);
        TaskCallbacks callbacks;
        callbacks.onInitialized = [graph, seed] {
            return tasksAfter(*graph, seed, std::nullopt);
        };
        callbacks.onCompleted = [graph, seed](const Task& task, const Result&) {
            return tasksAfter(*graph, seed, stageIndex(seed, task));
        };
        return callbacks;
    };

    pipeline.sink = [graph, options = config.output, &stats](auto& queue) {
        ConsoleSink::Config output;
        output.per_frame = options.per_frame;
        output.per_task = options.per_task;
        output.task_name = [graph](const Frame& frame, const Task& task) {
            return graph->tasks.at(stageIndex(firstSeed(*graph, frame), task)).name;
        };
        return std::make_unique<ConsoleSink>(queue, std::move(output), stats);
    };

    if (config.executors.cpu)
        pipeline.cpu = makeExecutorWithMock<CPUExecutor>;
    if (config.executors.npu)
        pipeline.npu = makeExecutorWithMock<NPUExecutor>;
    if (config.executors.gpu)
        pipeline.gpu = makeExecutorWithMock<GPUExecutor>;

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
