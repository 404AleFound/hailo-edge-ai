#pragma once

#include "framework/types.hpp"
#include "workflow/mock_graph.hpp"

#include <cstddef>
#include <cstdint>
#include <string>

namespace vvision {

struct DemoConfig {
    struct Input {
        std::uint32_t source_id;
        FrameId first_id;
        std::uint32_t count;
        std::uint32_t fps;
        bool realtime;
        int width;
        int height;
        cv::Scalar bgr;
    } input;

    struct PipelineOptions {
        std::size_t input_capacity;
        std::size_t context_capacity;
        std::size_t device_capacity;
    } pipeline;

    struct Executors {
        bool cpu;
        bool npu;
        bool gpu;
    } executors;

    MockGraph graph;

    struct Output {
        bool show_config;
        bool per_frame;
        bool per_task;
        bool summary;
    } output;
};

DemoConfig loadConfig(const std::string& path);

} // namespace vvision
