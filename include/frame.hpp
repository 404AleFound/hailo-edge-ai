#pragma once

#include <chrono>
#include <cstdint>
#include <vector>

namespace hailo_edge_ai {

using Bytes = std::vector<uint8_t>;
using Clock = std::chrono::steady_clock;

struct Frame {
    Frame();

    static constexpr int width = 640;
    static constexpr int height = 480;
    static constexpr int stride = width * 2;

    uint64_t id = 0;
    Clock::time_point received{};
    Bytes yuyv;
};

} // namespace hailo_edge_ai
