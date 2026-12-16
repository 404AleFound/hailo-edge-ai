#pragma once

#include <chrono>
#include <cstdint>

namespace vvision {


using FrameId = std::uint64_t;                      // 帧编号

using TaskId = std::uint64_t;                       // 任务编号

using VehicleId = std::uint32_t;                    // 一张图片中的车辆编号

using TrackId = std::uint64_t;                      // 车辆在连续帧中的追踪编号

using Clock = std::chrono::steady_clock;            // 负责存储当前时间

using TimePoint = Clock::time_point;                // 某一时刻的时间值

// 任务类型
enum class TaskType {
    VehicleDetection,                               // 车辆检测

    VehicleTracking,                                // 车辆追踪

    PlateDetection,                                 // 车牌检测

    PlateOCR,                                       // 车牌识别

    VehicleClassification,                          // 车辆特性分类

    ResultFusion                                    // 结果融合
};

// 任务状态
enum class TaskState { 
    Pending,                                        // 挂起 

    Ready,                                          // 就绪

    Running,                                        // 运行

    Completed,                                      // 完成

    Failed,                                         // 失败

    Cancelled                                       // 取消
};

// 任务推理设备
enum class DeviceType { 
    CPU,                                            // CPU 设备

    NPU,                                            // NPU 设备

    GPU,                                            // GPU 设备

    Mock                                            // Mock 设备
};

// 任务优先级
enum class TaskPriority { 
    Low,                                            // 低
    
    Normal,                                         // 中

    High,                                           // 高
    
    Critical                                        // 关键
};

} // namespace vvision
