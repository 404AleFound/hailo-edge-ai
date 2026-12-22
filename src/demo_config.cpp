#include "demo_config.hpp"

#include <yaml-cpp/yaml.h>

#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <limits>
#include <set>
#include <sstream>
#include <stdexcept>
#include <unordered_map>
#include <utility>

namespace vvision {
namespace {

// 配置项必须显式给出。拼错、重复或遗漏字段时，在启动线程前报错。
void
checkFields(const YAML::Node& node, const std::string& section, std::set<std::string> fields)
{
    if (!node.IsMap())
        throw std::invalid_argument(section + " must be a mapping");

    for (const auto& entry : node) {
        const auto key = entry.first.as<std::string>();
        if (!fields.erase(key))
            throw std::invalid_argument("Unknown or duplicate field: " + section + "." + key);
    }

    if (!fields.empty())
        throw std::invalid_argument("Missing field: " + section + "." + *fields.begin());
}

TaskDevice
parseDevice(const std::string& name)
{
    if (name == "CPU") return TaskDevice::CPU;
    if (name == "NPU") return TaskDevice::NPU;
    if (name == "GPU") return TaskDevice::GPU;
    throw std::invalid_argument("Unknown task device: " + name);
}

DemoConfig::Graph
readGraph(const YAML::Node& graph)
{
    checkFields(graph, "graph", {"type", "seed", "tasks"});
    if (graph["type"].as<std::string>() != "mock")
        throw std::invalid_argument("graph.type must be mock");

    const auto tasks = graph["tasks"];
    if (!tasks.IsSequence() || tasks.size() == 0)
        throw std::invalid_argument("graph.tasks must be a non-empty list");

    DemoConfig::Graph config;
    config.seed = graph["seed"].as<std::uint64_t>();
    std::unordered_map<std::string, std::size_t> indices;
    constexpr std::uint64_t max_ms = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::nanoseconds::max()).count();
    for (const auto& node : tasks) {
        checkFields(node, "graph.tasks", {"name", "after", "device", "min_ms", "max_ms", "fail_rate"});

        DemoConfig::Stage stage;
        stage.name = node["name"].as<std::string>();
        stage.device = parseDevice(node["device"].as<std::string>());
        stage.min_ms = node["min_ms"].as<std::uint64_t>();
        stage.max_ms = node["max_ms"].as<std::uint64_t>();
        stage.fail_rate = node["fail_rate"].as<float>();

        if (node["name"].IsNull() || stage.name.empty())
            throw std::invalid_argument("Missing task name");
        if (stage.min_ms > stage.max_ms || stage.max_ms > max_ms)
            throw std::invalid_argument("Invalid delay range: " + stage.name);
        if (!std::isfinite(stage.fail_rate) || stage.fail_rate < 0 || stage.fail_rate > 1)
            throw std::invalid_argument("Invalid fail_rate: " + stage.name);

        // 名称只在启动时解析。前置任务必须先声明，防止循环依赖。
        if (!node["after"].IsNull()) {
            const auto parent = node["after"].as<std::string>();
            const auto it = indices.find(parent);
            if (it == indices.end())
                throw std::invalid_argument(stage.name + " must follow an earlier task: " + parent);
            stage.after = it->second;
        }
        if (!indices.emplace(stage.name, config.tasks.size()).second)
            throw std::invalid_argument("Duplicate task name: " + stage.name);
        config.tasks.push_back(std::move(stage));
    }
    return config;
}

} // namespace

DemoConfig
loadConfig(const std::string& path)
{
    std::ifstream file(path);
    if (!file)
        throw std::runtime_error("Cannot open configuration: " + path);

    std::ostringstream text;
    text << file.rdbuf();
    const auto root = YAML::Load(text.str());
    checkFields(root, "config", {"input", "pipeline", "executors", "graph", "output"});

    DemoConfig config;

    // 虚拟帧输入
    const auto input = root["input"];
    checkFields(input, "input", {"mode", "source_id", "first_id", "count", "fps",
                                 "realtime", "width", "height", "bgr"});
    if (input["mode"].as<std::string>() != "manual")
        throw std::invalid_argument("input.mode must be manual");

    auto& frame = config.input;
    frame.source_id = input["source_id"].as<std::uint32_t>();
    frame.first_id = input["first_id"].as<FrameId>();
    frame.count = input["count"].as<std::uint32_t>();
    frame.fps = input["fps"].as<std::uint32_t>();
    frame.realtime = input["realtime"].as<bool>();
    frame.width = input["width"].as<int>();
    frame.height = input["height"].as<int>();
    if (!frame.count || !frame.fps || frame.width <= 0 || frame.height <= 0)
        throw std::invalid_argument("input count, fps, width and height must be positive");
    if (frame.first_id > std::numeric_limits<FrameId>::max() - (frame.count - 1))
        throw std::invalid_argument("Frame IDs would overflow");

    const auto bgr = input["bgr"];
    if (!bgr.IsSequence() || bgr.size() != 3)
        throw std::invalid_argument("input.bgr requires three values");
    for (int i = 0; i < 3; ++i) {
        const int value = bgr[i].as<int>();
        if (value < 0 || value > 255)
            throw std::invalid_argument("input.bgr values must be in [0, 255]");
        frame.bgr[i] = value;
    }

    // 调度与队列
    const auto pipeline = root["pipeline"];
    checkFields(pipeline, "pipeline", {"scheduler", "input_capacity", "context_capacity", "device_capacity"});
    if (pipeline["scheduler"].as<std::string>() != "fifo")
        throw std::invalid_argument("pipeline.scheduler must be fifo");
    config.pipeline.input_capacity = pipeline["input_capacity"].as<std::size_t>();
    config.pipeline.context_capacity = pipeline["context_capacity"].as<std::size_t>();
    config.pipeline.device_capacity = pipeline["device_capacity"].as<std::size_t>();
    if (!config.pipeline.input_capacity || !config.pipeline.context_capacity || !config.pipeline.device_capacity)
        throw std::invalid_argument("Queue capacities must be positive");

    // 执行器与任务图
    const auto devices = root["executors"];
    checkFields(devices, "executors", {"cpu", "npu", "gpu"});
    config.executors.cpu = devices["cpu"].as<bool>();
    config.executors.npu = devices["npu"].as<bool>();
    config.executors.gpu = devices["gpu"].as<bool>();
    config.graph = readGraph(root["graph"]);

    // 输出
    const auto output = root["output"];
    checkFields(output, "output", {"sink", "show_config", "per_frame", "per_task", "summary"});
    if (output["sink"].as<std::string>() != "console")
        throw std::invalid_argument("output.sink must be console");
    config.output.show_config = output["show_config"].as<bool>();
    config.output.per_frame = output["per_frame"].as<bool>();
    config.output.per_task = output["per_task"].as<bool>();
    config.output.summary = output["summary"].as<bool>();

    if (config.output.show_config)
        std::cout << "[config] " << path << '\n' << text.str() << '\n';
    return config;
}

} // namespace vvision
