#include "workflow/graph_vehicle.hpp"

#include <cmath>
#include <limits>
#include <stdexcept>
#include <utility>
#include <variant>

namespace vvision {
namespace {

// 检测框统一使用原图坐标，裁剪到图像边界。
cv::Rect2f clip(const cv::Rect2f& bounds, const cv::Rect2f& box)
{
    if (box.empty() || !std::isfinite(box.x) || !std::isfinite(box.y) ||
        !std::isfinite(box.width) || !std::isfinite(box.height))
        return {};
    return box & bounds;
}

TaskList
vehicleSuccessors(const cv::Rect2f& bounds, const Task& task, const Result& result)
{
    TaskList successors;

    switch (task.type) {
    case TaskType::VehicleDetection: {
        const auto& detections = std::get<VdOutput>(result.output);
        const auto count = detections.rois.size();
        if (detections.clss.size() != count || detections.confs.size() != count)
            throw std::invalid_argument("Inconsistent vehicle detection vectors");

        VtParams tracking;
        tracking.targets.reserve(count);
        for (std::size_t i = 0; i < count; ++i) {
            const auto roi = clip(bounds, detections.rois[i]);
            if (roi.empty())
                continue;
            if (detections.clss[i] > std::numeric_limits<int>::max())
                throw std::out_of_range("Invalid vehicle class ID");

            // 保留检测数组下标，过滤无效框后 Sink 仍能关联原始结果。
            tracking.targets.push_back({i, roi, detections.confs[i],
                                        static_cast<int>(detections.clss[i])});
        }

        successors.reserve(2 * tracking.targets.size() + 1);
        for (const auto& target : tracking.targets) {
            successors.push_back(Task{TaskDevice::NPU, TaskType::VehicleClassification,
                VcParams{target.v_id, target.bbox}});
            successors.push_back(Task{TaskDevice::NPU, TaskType::PlateDetection,
                PdParams{target.v_id, target.bbox}});
        }
        // 无检测目标也要推进一次追踪器的轨迹生命周期。
        successors.push_back(Task{TaskDevice::CPU, TaskType::VehicleTracking, std::move(tracking)});
        break;
    }
    case TaskType::PlateDetection: {
        const auto& vehicle = std::get<PdParams>(task.params);
        const auto& plate = std::get<PdOutput>(result.output);
        const auto roi = clip(bounds, plate.p_roi);
        if (!roi.empty())
            successors.push_back(Task{TaskDevice::NPU, TaskType::PlateOcr, PoParams{vehicle.v_id, roi}});
        break;
    }
    case TaskType::PlateOcr:
    case TaskType::VehicleClassification:
    case TaskType::VehicleTracking:
    case TaskType::Mock:
        break; // 叶子任务的结果由 Sink 汇总。
    }

    return successors;
}

} // namespace

TaskCallbacks
makeVehicleCallbacks(const Frame& frame)
{
    const cv::Rect2f bounds{0, 0, static_cast<float>(frame.width()), static_cast<float>(frame.height())};
    TaskCallbacks callbacks;
    callbacks.onInitialized = [] {
        return TaskList{{TaskDevice::NPU, TaskType::VehicleDetection, VdParams{}}};
    };
    callbacks.onCompleted = [bounds](const Task& task, const Result& result) {
        return vehicleSuccessors(bounds, task, result);
    };
    return callbacks;
}

} // namespace vvision
