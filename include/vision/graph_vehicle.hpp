#pragma once

#include "core/graph.hpp"

namespace vvision {

class VehicleGraph final : public TaskGraph {
private:
    // 车辆识别任务的算法关系
    TaskList onInitialize(const Frame& frame) const override;               // 初始化车辆检测任务
    TaskList onCompleted(const Frame& frame, const Task& task,
                         const Result& result) const override;             // 根据检测结果创建后继任务
};

} // namespace vvision
