#pragma once

#include "metrics.hpp"
#include <atomic>
#include <memory>
#include <mutex>
#include <vector>

namespace vvision {

// 独立持有一批测评记录，读取和导出时无需访问 Profiler 内部容器。
struct MetricsSnapshot {
    std::vector<TaskMetrics> tasks;
    std::vector<FrameMetrics> frames;
    std::vector<SystemMetrics> systems;
};

class Profiler {
public:
    /**
     * ============================================================
     * 数据记录
     * ============================================================
     */
    // 初始化时预分配，每个分区独立写入，容量为分区数乘以每区槽数。
    explicit Profiler(std::size_t slots_per_lane = 1024, std::size_t lanes = 8);
    ~Profiler();

    // 仅尝试写入，不等待其他线程。失败返回 false 并累计丢样数。
    bool recordTask(const TaskMetrics& metrics) noexcept;
    bool recordFrame(const FrameMetrics& metrics) noexcept;
    bool recordSystem(const SystemMetrics& metrics) noexcept;

    // 实例生命周期内的累计丢样数，取走数据或清空时不归零。
    std::size_t droppedCount() const noexcept;

    /**
     * ============================================================
     * 数据读取与清理
     * ============================================================
     */
    // 由采集线程调用。逐区读取，跨分区不保证时间顺序。
    MetricsSnapshot snapshot() const;
    MetricsSnapshot drain();
    void reset();

private:
    struct Lane;
    template<class T> bool record(const T& metrics) noexcept;
    MetricsSnapshot read(bool consume) const;

    const std::size_t capacity_, lane_count_;
    std::unique_ptr<Lane[]> lanes_;
    std::atomic<std::size_t> dropped_{0};
    mutable std::mutex reader_mutex_;
};

} // namespace vvision
