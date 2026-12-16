#pragma once

#include "../core/frame.hpp"

#include <atomic>
#include <chrono>
#include <cmath>
#include <thread>

namespace vvision {

struct AlgorithmResult {
    bool success{};

    std::string error_message;

    double preprocess_ms{};

    double inference_ms{};
    
    double postprocess_ms{};
};

class IAlgorithm {
public:

    virtual ~IAlgorithm() = default;

    virtual bool initialize() = 0;

    virtual AlgorithmResult execute(const Task&, FrameContext&) = 0;

    virtual TaskType taskType() const = 0;

    virtual void shutdown() = 0;
};

using AlgorithmPtr = std::shared_ptr<IAlgorithm>;

// 用于调度和执行器测试，只模拟耗时和执行结果，不生成检测数据。
class MockAlgorithm final : public IAlgorithm {
public:
    explicit MockAlgorithm(TaskType type, double latency_ms, bool simulate_failure = false)
        : type_(type), latency_ms_(latency_ms), simulate_failure_(simulate_failure) {}

    bool initialize() override
    {
        if (!std::isfinite(latency_ms_) || latency_ms_ < 0) return false;
        initialized_.store(true);
        return true;
    }

    AlgorithmResult execute(const Task& task, FrameContext& context) override
    {
        if (!initialized_.load()) return {false, "MockAlgorithm not initialized"};
        if (task.type != type_) return {false, "Task type mismatch"};
        if (context.cancelled.load()) return {false, "Frame cancelled"};

        // 记录实际等待时间，包含线程调度带来的延迟。
        using Milliseconds = std::chrono::duration<double, std::milli>;
        const auto start = Clock::now();
        std::this_thread::sleep_for(Milliseconds(latency_ms_));

        AlgorithmResult result;
        result.inference_ms = Milliseconds(Clock::now() - start).count();
        if (context.cancelled.load())
            result.error_message = "Frame cancelled";
        else if (simulate_failure_)
            result.error_message = "Simulated algorithm failure";
        else
            result.success = true;
        return result;
    }

    TaskType taskType() const override { return type_; }

    // 停止接收新调用，已开始的模拟计算继续完成。
    void shutdown() override { initialized_.store(false); }

private:
    const TaskType type_;
    const double latency_ms_;
    const bool simulate_failure_;
    std::atomic<bool> initialized_{false};
};

} // namespace vvision
