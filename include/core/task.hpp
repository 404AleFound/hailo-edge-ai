#pragma once

#include "core/params.hpp"

#include <cstdint>
#include <exception>
#include <memory>
#include <optional>

namespace vvision {

using TaskId = std::size_t;
using TaskIds = std::vector<TaskId>;

enum class TaskDevice { 
    CPU,                                            // cpu 设备
    NPU,                                            // npu 设备
    GPU                                             // gpu 设备
};

enum class TaskState { 
    Pending,                                        // 创建
    Accepted,                                       // 接受，进去任务队列中
    Running,                                        // 执行，开始计算执行
    Completed,                                      // 完成，完成计算执行
    Failed,                                         // 失败，计算执行失败
    Cancelled                                       // 取消，无法进入任务队列
};

enum class TaskType {
    Mock,
    PlateDetection,
    PlateOcr,
    VehicleClassification,
    VehicleDetection,
    VehicleTracking
};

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
} // namespace vvision
