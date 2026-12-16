#pragma once

#include "types.hpp"

#include <cstddef>
#include <optional>
#include <string>
#include <vector>
#include <mutex>
#include <unordered_map>

namespace vvision {

// 推理任务类型
struct Task {
   
    TaskId id{};                                                    // 任务编号
    
    FrameId frame_id{};                                             // 任务需要输入的图像帧编号
    
    TaskType type = TaskType::VehicleDetection;                     // 任务类型
    
    std::optional<VehicleId> vehicle_id;                            // 一张图中的车辆编号
    
    DeviceType device = DeviceType::CPU;                            // 任务推理设备

    TaskPriority priority = TaskPriority::Normal;                   // 任务优先级
    
    double estimated_cost_ms{};                                     // 预计执行耗时，单位为毫秒

    std::optional<TimePoint> deadline;                              // 可选：当前任务的最迟完成时间

    // ======================================================================
    // Only TaskGraph updates dependencies and state after insertion.
    // ======================================================================
    
    std::vector<TaskId> dependencies;                               // 任务的前驱任务

    std::vector<TaskId> successors;                                 // 任务的后继任务

    std::size_t remaining_dependencies{};                           // 尚未完成的前驱任务数量

    TaskState state = TaskState::Pending;                           // 任务状态
    
    std::string error_message;                                      // 错误信息
};


// 管理单帧内的任务依赖和状态变化
class TaskGraph {
public:
    
    void addTask(Task task);                                        // 添加任务
    
    void addDependency(TaskId predecessor, TaskId successor);       // 添加依赖，后继任务需等待前驱任务完成

    std::optional<Task> getTask(TaskId id) const;                   // 在锁保护下读取任务副本，未找到时返回空值

    std::vector<TaskId> collectReadyTasks();                        // 收集依赖已满足的任务并将其标记为就绪
    
    bool markRunning(TaskId id);                                    // 尝试将就绪任务切换为运行状态
    
    std::vector<TaskId> markCompleted(TaskId id);                   // 标记任务完成，返回本次新就绪的后继任务编号

    void markFailed(TaskId id, const std::string& reason);          // 记录任务失败及原因

    void cancelTask(TaskId id);                                     // 取消指定任务
    
    void seal();                                                    // 封闭任务图，停止添加任务和依赖关系
    
    bool isFinished() const;                                        // 判断任务图是否已封闭且所有任务均已结束

    std::size_t size() const;                                       // 图中的任务总数

private:
    
    mutable std::mutex mutex_;                                      // 保护任务图及状态计数的并发读写
    
    std::unordered_map<TaskId, Task> tasks_;                        // 按任务编号查找任务

    std::size_t finished_count_{};                                  // 已完成、失败或取消的任务总数

    bool sealed_{};                                                 // 任务图是否已封闭

};

} // namespace vvision
