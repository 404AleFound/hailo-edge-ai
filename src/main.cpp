#include "demo_config.hpp"
#include "vision/executor_cpu.hpp"
#include "vision/executor_gpu.hpp"
#include "vision/executor_npu.hpp"
#include "vision/pipeline.hpp"
#include "vision/sink_console.hpp"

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
firstSeed(const DemoConfig::Graph& graph, const  Frame&frame)
{
    return graph.seed + frame.id * graph.tasks.size();
}

std::size_t
stageIndex(const DemoConfig::Graph& graph, const Frame& frame, const Task& task)
{
    return std::get<MkParams>(task.params).seed - firstSeed(graph, frame);
}

class MockGraph final : public TaskGraph {
public:
    explicit MockGraph(const DemoConfig::Graph& graph) : graph_(graph) {}

private:
    TaskList tasksAfter(const Frame& frame, std::optional<std::size_t> parent) const
    {
        TaskList tasks;
        for (std::size_t i = 0; i < graph_.tasks.size(); ++i) {
            const auto& stage = graph_.tasks[i];
            if (stage.after != parent)
                continue;

            MkParams params{firstSeed(graph_, frame) + i, stage.min_ms, stage.max_ms, stage.fail_rate};
            tasks.push_back(Task{stage.device, TaskType::Mock, params});
        }
        return tasks;
    }

    TaskList onInitialize(const Frame& frame) const override
    {
        return tasksAfter(frame, std::nullopt);
    }

    TaskList onCompleted(const Frame& frame, const Task& task, const Result&) const override
    {
        return tasksAfter(frame, stageIndex(graph_, frame, task));
    }

    const DemoConfig::Graph& graph_;
};

// =============================================================================================
// 流水线组件装配
// =============================================================================================

Pipeline::Config
makePipelineConfig(const DemoConfig& config, ConsoleSink::Stats& stats)
{
    Pipeline::Config pipeline;
    pipeline.input_capacity = config.pipeline.input_capacity;
    pipeline.context_capacity = config.pipeline.context_capacity;
    pipeline.device_capacity = config.pipeline.device_capacity;

    pipeline.source = nullptr;      // 手动送帧，不启动 Source 线程
    pipeline.sink = [&config, &stats](auto& queue) {
        ConsoleSink::Config output;
        output.per_frame = config.output.per_frame;
        output.per_task = config.output.per_task;
        output.task_name = [graph = config.graph](const Frame& frame, const Task& task) {
            return graph.tasks.at(stageIndex(graph, frame, task)).name;
        };
        return std::make_unique<ConsoleSink>(queue, std::move(output), stats);
    };
    pipeline.graph_factory = [&config] {
        return std::make_unique<MockGraph>(config.graph);
    };

    if (config.executors.cpu)
        pipeline.cpu = [](auto& queue, auto finish) {
            return std::make_unique<CPUExecutor>(queue, std::move(finish));
        };
    if (config.executors.npu)
        pipeline.npu = [](auto& queue, auto finish) {
            return std::make_unique<NPUExecutor>(queue, std::move(finish));
        };
    if (config.executors.gpu)
        pipeline.gpu = [](auto& queue, auto finish) {
            return std::make_unique<GPUExecutor>(queue, std::move(finish));
        };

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
