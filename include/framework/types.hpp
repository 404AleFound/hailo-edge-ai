#pragma once

#include <opencv2/core/mat.hpp>
#include <opencv2/core/types.hpp>

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <exception>
#include <functional>
#include <list>
#include <memory>
#include <optional>
#include <variant>
#include <vector>

namespace vvision {

// ================================================
// 帧数据与时间类型
// ================================================

using FrameId = std::uint64_t;                      // 帧编号
using Clock = std::chrono::steady_clock;            // 负责存储当前时间
using TimePoint = Clock::time_point;                // 某一时刻的时间值

// 原始图像帧，采集缓冲区会被复用时需先复制图像
struct Frame {
    FrameId         id{};                           // 帧编号
    std::uint32_t   source_id{};                    // 摄像头或视频源编号
    std::uint64_t   sequence{};                     // 当前视频源内的帧序号
    cv::Mat         image;                          // 图像像素数据
    TimePoint       capture_time{};                 // 采集时刻，用于计算端到端延迟
    std::int64_t    pts_us{};                       // 视频播放时间戳，单位为微秒

    int width() const { return image.cols; }        // 获取图像帧的宽，单位像素
    int height() const { return image.rows; }       // 获取图像帧的高，单位像素
};

// ================================================
// 任务编号、设备及状态
// ================================================

using TaskId = std::size_t;
using TaskIds = std::vector<TaskId>;

enum class TaskDevice {
    CPU,                                            // cpu 设备
    NPU,                                            // npu 设备
    GPU                                             // gpu 设备
};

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

// ================================================
// 上下文与任务调度
// ================================================

// 根据输入帧生成任务回调。回调需要的帧信息应按值捕获，避免保留工厂参数的引用。
using TaskCallbacksFactory = std::function<
    TaskCallbacks(const Frame&)
>;

class Context;

// 设备队列中的工作项，通过上下文和任务编号定位任务。
struct WorkItem {
    TaskId                   taskid;
    std::shared_ptr<Context> ctx;
};

// 按登记顺序维护的活跃上下文集合。
using ActiveContexts = std::list<std::shared_ptr<Context>>;

// 从活跃上下文中选择指定设备的就绪任务，未找到时返回 std::nullopt。
// 输入线程和 Executor 可并发调用策略。策略应自行同步共享状态，不保留列表引用或迭代器。
using SchedulePolicy = std::function<
    std::optional<WorkItem>(const ActiveContexts&, TaskDevice)
>;

} // namespace vvision
