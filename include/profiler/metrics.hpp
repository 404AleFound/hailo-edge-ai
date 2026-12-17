#pragma once

#include "../core/types.hpp"

#include <cstddef>
#include <optional>

namespace vvision {

/**
 * ============================================================
 * 任务级性能数据
 * ============================================================
 */
struct TaskMetrics {
    // 不同帧可复用任务编号，使用帧编号和任务编号共同定位任务
    FrameId frame_id{};                                 // 帧编号
    TaskId task_id{};                                   // 任务编号
    std::optional<VehicleId> vehicle_id;                // 整帧任务留空
    TaskType type = TaskType::VehicleDetection;         // 任务类型
    DeviceType device = DeviceType::CPU;                // 设备类型
    TaskState state = TaskState::Pending;               // 任务状态

    // 任务生命周期，未经历的阶段留空
    TimePoint create_time{};                            // 任务加入依赖图的时间
    std::optional<TimePoint> ready_time;                // 任务就绪并提交调度器时的时间
    std::optional<TimePoint> start_time;                // 开始执行算法的时间
    std::optional<TimePoint> finish_time;               // 任务完成、失败或取消

    /**
     * 时间关系如下
     *  create_time     ready_time     start_time                 finish_time
     *       ●──────────────●──────────────●──────────────────────────●
     *       │   依赖等待    │   调度等待    │ 前处理 │ 推理 │ 后处理  
     *       ●──────────────●──────────────●──────────────────────────●
     */

    // 算法内部各阶段独立计时，单位为毫秒，未测量时留空
    std::optional<double> preprocess_ms;                // 前处理耗时，如图像缩放、归一化
    std::optional<double> inference_ms;                 // 推理耗时，从提交模型输入到获得输出
    std::optional<double> postprocess_ms;               // 后处理耗时，如检测框解码、NMS 和坐标还原
};

/**
 * ============================================================
 * 帧级性能数据
 * ============================================================
 */
struct FrameMetrics {
    FrameId frame_id{};

    // 使用同一单调时钟，未采集或未经历的阶段留空
    std::optional<TimePoint> capture_time;              // 原始图像采集时刻
    std::optional<TimePoint> enqueue_time;              // 成功进入输入队列
    std::optional<TimePoint> start_time;                // 创建帧上下文并开始处理
    std::optional<TimePoint> finish_time;               // 帧处理结束，调用输出回调前

    std::size_t vehicle_count{};                        // 检测到的车辆数
    std::size_t task_count{};                           // 任务图中的节点总数
    std::size_t completed_count{};                      // 成功完成的任务数
    std::size_t failed_count{};                         // 执行失败的任务数
    std::size_t cancelled_count{};                      // 已取消的任务数

    bool success = false;                               // 帧处理成功
    bool dropped = false;                               // 帧被丢弃，区别于算法执行失败
};

/**
 * ============================================================
 * 系统级性能数据
 * ============================================================
 */
struct SystemMetrics {
    // 采样时刻的状态，未启用或未采样时留空
    TimePoint timestamp{};
    std::optional<std::size_t> active_frames;       // 活跃帧数
    std::optional<std::size_t> frame_queue_size;    // 等待处理的输入帧数
    std::optional<std::size_t> cpu_queue_size;      // CPU 排队任务数
    std::optional<std::size_t> npu_queue_size;      // NPU 排队任务数
    std::optional<std::size_t> cpu_active;          // CPU 在途任务数
    std::optional<std::size_t> npu_active;          // NPU 在途任务数
    std::optional<double> process_rss_mib;          // 进程常驻内存，单位 MiB

    // 统计窗口为 [window_start, timestamp)，无有效窗口时不计算
    std::optional<TimePoint> window_start;
    std::optional<double> cpu_usage_pct;            // 整机 CPU 平均利用率，0 到 100
    std::optional<double> npu_usage_pct;            // NPU 平均利用率，0 到 100
    std::optional<double> worker_busy_pct;          // CPU 工作线程忙碌时间占比，0 到 100
    std::optional<double> fps;                      // 成功完成帧数除以窗口秒数

    // 统计窗口内完成且有有效采集时间的成功帧，延迟为完成时刻减采集时刻
    std::size_t latency_samples{};
    std::optional<double> latency_p50_ms;
    std::optional<double> latency_p95_ms;
    std::optional<double> latency_p99_ms;
};

} // namespace vvision
