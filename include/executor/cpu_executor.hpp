#pragma once

#include "executor.hpp"
#include "../scheduler/scheduler.hpp"
#include <thread>
#include <unordered_map>
#include <vector>

namespace vvision {

// 每个 CPU 队列对应一个线程池，调度器必须比线程池存活更久。
class CPUExecutor final : public IExecutor {
public:
    CPUExecutor(IScheduler& scheduler, std::size_t threads, Completion done);
    ~CPUExecutor() override;

    // 注册和生命周期操作由控制线程调用。算法和回调可能被并发调用。
    void registerAlgorithm(AlgorithmPtr algorithm);
    void start() override;
    void waitAll() override;
    void shutdown() override;

private:
    void workerLoop();
    AlgorithmResult execute(const WorkItem& item);

    IScheduler& scheduler_;
    const std::size_t thread_count_;
    Completion done_;
    std::unordered_map<TaskType, AlgorithmPtr> algorithms_;
    std::vector<std::thread> workers_;
    bool stopped_ = false;
};

} // namespace vvision
