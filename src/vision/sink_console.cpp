#include "vision/sink_console.hpp"

#include <chrono>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <utility>

namespace vvision {
namespace {

const char*
deviceName(TaskDevice device)
{
    switch (device) {
    case TaskDevice::CPU: return "CPU";
    case TaskDevice::NPU: return "NPU";
    case TaskDevice::GPU: return "GPU";
    }
    return "Unknown";
}

} // namespace

ConsoleSink::ConsoleSink(ContextQueue& queue, Config config, Stats& total)
    : ISink(queue), config_(std::move(config)), total_(total) {}

// =============================================================================================
// 任务名称
// =============================================================================================

std::string
ConsoleSink::taskName(const Frame& frame, const Task& task) const
{
    if (config_.task_name) {
        try {
            auto name = config_.task_name(frame, task);
            if (!name.empty())
                return name;
        } catch (...) {
            // 自定义名称解析失败时仍输出任务类型，避免中断后续帧的消费
        }
    }

    switch (task.type) {
    case TaskType::Mock:                  return "Mock";
    case TaskType::PlateDetection:        return "PlateDetection";
    case TaskType::PlateOcr:              return "PlateOcr";
    case TaskType::VehicleClassification: return "VehicleClassification";
    case TaskType::VehicleDetection:      return "VehicleDetection";
    case TaskType::VehicleTracking:       return "VehicleTracking";
    }
    return "Unknown";
}

// =============================================================================================
// 按帧登记顺序等待并输出结果
// =============================================================================================

void
ConsoleSink::waitFinished(Context& ctx)
{
    ctx.waitFinished();
}

void
ConsoleSink::consume(const Context& ctx)
{
    const auto& frame = ctx.data();
    const auto latency = std::chrono::duration<double, std::milli>(Clock::now() - frame.capture_time);
    const auto count = ctx.amount();
    Stats stats;
    std::ostringstream output;

    for (TaskId id = 0; id < count; ++id) {
        const char* state;
        switch (ctx.getState(id)) {
        case TaskState::Completed:
            state = "Completed";
            ++stats.completed;
            break;
        case TaskState::Failed:
            state = "Failed";
            ++stats.failed;
            break;
        case TaskState::Cancelled:
            state = "Cancelled";
            ++stats.cancelled;
            break;
        default:
            state = "Unfinished";
            break;
        }

        if (config_.per_task) {
            const auto& task = ctx.getTask(id);
            output << "[task] frame=" << frame.id << " id=" << id << " " << taskName(frame, task)
                   << " " << deviceName(task.device) << " " << state << '\n';
        }
    }

    if (config_.per_frame) {
        output << "[frame] id=" << frame.id << " pts_us=" << frame.pts_us
               << " completed=" << stats.completed << " failed=" << stats.failed
               << " cancelled=" << stats.cancelled << " latency_ms=" << std::fixed
               << std::setprecision(2) << latency.count() << '\n';
    }

    if (config_.per_task || config_.per_frame)
        std::cout << output.str();

    ++total_.frames;
    total_.completed += stats.completed;
    total_.failed += stats.failed;
    total_.cancelled += stats.cancelled;
}

} // namespace vvision
