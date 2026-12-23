#pragma once

#include "common/types.hpp"
#include "framework/task.hpp"

#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace vvision {

// 配置顺序决定阶段编号。after 为空时，该阶段在初始化帧时创建。
struct MockGraph {
    struct Stage {
        std::string name;
        std::optional<std::size_t> after;
        TaskDevice device;
        std::uint64_t min_ms;
        std::uint64_t max_ms;
        float fail_rate;
    };

    std::uint64_t seed;
    std::vector<Stage> tasks;

    std::string taskName(const Task&) const;
};

// 各帧共享只读配置，每帧独立生成任务和回调。
TaskCallbacksFactory makeMockCallbacksFactory(std::shared_ptr<const MockGraph> graph);

} // namespace vvision
