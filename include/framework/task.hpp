#pragma once

#include "common/types.hpp"

#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <variant>
#include <vector>

namespace vvision {

enum class TaskState {
    Pending,                                        // 创建
    Accepted,                                       // 调度器已接受任务，入队失败时转为 Cancelled
    Running,                                        // 执行，开始计算执行
    Completed,                                      // 完成，完成计算执行
    Failed,                                         // 失败，计算执行失败
    Cancelled                                       // 取消，无法进入任务队列
};

enum class TaskType {
    Mock
};

// ================================================
// 任务参数与计算结果
// ================================================

// 默认参数为空。失败时用 EpOutput 表示没有有效输出。
struct EpParams {};
struct EpOutput {};

struct MkParams {
    std::uint64_t seed{1749};
    std::uint64_t min_delay_ms{500};
    std::uint64_t max_delay_ms{2000};
    float         f_rate{0.1f};
    std::size_t   stage{};          // 在任务图配置中的下标，与实际派发顺序无关
};

struct MkOutput {
    bool Success;
};

using TaskParams = std::variant<EpParams, MkParams>;
using TaskOutput = std::variant<EpOutput, MkOutput>;

struct Task {
    const TaskDevice device;
    const TaskType type;
    const TaskParams params;
};

struct Result {
    TaskOutput output;
    std::exception_ptr error;

    bool success() const noexcept {
        return !std::holds_alternative<EpOutput>(output) && !error;
    }
};

// ================================================
// 任务生命周期回调
// ================================================

using TaskList = std::vector<Task>;

// 任务生命周期回调函数，返回本次派生的任务，由图统一登记。
struct TaskCallbacks {
    std::function<TaskList()>                               onInitialized;
    std::function<TaskList(const Task&)>                    onAccepted;  // 在尝试入队前触发
    std::function<TaskList(const Task&)>                    onStarted;
    std::function<TaskList(const Task&, const Result&)>     onCompleted;
    std::function<TaskList(const Task&, const Result&)>     onFailed;
    std::function<TaskList(const Task&)>                    onCancelled;
};

// 根据输入帧生成任务回调。回调需要的帧信息应按值捕获，避免保留工厂参数的引用。
using TaskCallbacksFactory = std::function<
    TaskCallbacks(const Frame&)
>;

} // namespace vvision
