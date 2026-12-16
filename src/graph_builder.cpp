#include "pipeline/graph_builder.hpp"
#include <algorithm>

namespace vvision {
namespace {
constexpr TaskId detection = 1, tracking = 2, fusion = 3;

void add(FrameContext& c, TaskId id, TaskType type,
         std::optional<VehicleId> vehicle = std::nullopt)
{
    Task task;
    task.id = id;
    task.frame_id = c.frame->id;
    task.vehicle_id = vehicle;
    task.type = type;
    task.device = DeviceType::CPU;
    c.task_graph.addTask(task);
}
}

void GraphBuilder::buildInitial(FrameContext& c) const
{
    add(c, detection, TaskType::VehicleDetection);
}

void GraphBuilder::expandAfterDetection(FrameContext& c) const
{
    std::vector<VehicleId> ids;
    {
        std::lock_guard<std::mutex> lock(c.result_mutex);
        for (const auto& entry : c.vehicles) ids.push_back(entry.first);
    }
    std::sort(ids.begin(), ids.end());

    // 空帧同样需要更新追踪状态并输出结果。
    auto& graph = c.task_graph;
    add(c, tracking, TaskType::VehicleTracking);
    add(c, fusion, TaskType::ResultFusion);
    graph.addDependency(detection, tracking);
    graph.addDependency(tracking, fusion);

    TaskId next = 4;
    for (auto vehicle : ids) {
        const auto plate = next++;
        const auto ocr = next++;
        const auto attributes = next++;
        add(c, plate, TaskType::PlateDetection, vehicle);
        add(c, ocr, TaskType::PlateOCR, vehicle);
        add(c, attributes, TaskType::VehicleClassification, vehicle);
        graph.addDependency(detection, plate);
        graph.addDependency(plate, ocr);
        graph.addDependency(detection, attributes);
        graph.addDependency(ocr, fusion);
        graph.addDependency(attributes, fusion);
    }
    graph.seal();
}

} // namespace vvision
