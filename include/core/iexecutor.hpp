#pragma once

#include "core/bqueue.hpp"
#include "core/context.hpp"
#include "core/ialgorithm.hpp"
#include "core/iinference_backend.hpp"

#include <functional>
#include <memory>
#include <unordered_map>
#include <utility>
#include <vector>

namespace vvision {

class IExecutor {
public:
    using FinishCallback = std::function<void(const WorkItem&, Result)>;
    using AlgorithmPtr = std::unique_ptr<IAlgorithm>;
    using BackendPtr = std::unique_ptr<IInferenceBackend>;

    struct Config {
        Config() = default;
        explicit Config(AlgorithmPtr algorithm) { algorithms.push_back(std::move(algorithm)); }

        BackendPtr backend;                         // Mock、追踪等算法可不配置后端
        std::vector<AlgorithmPtr> algorithms;        // 同一设备每种 TaskType 只注册一次
    };

    virtual ~IExecutor() = default;
    IExecutor(const IExecutor&) = delete;
    IExecutor& operator=(const IExecutor&) = delete;

    TaskDevice device() const noexcept { return device_; }
    bool hasAlgorithm(TaskType type) const;

    // 单个计算线程调用，队列关闭且取空后退出。
    void run();

protected:
    IExecutor(TaskDevice device, BQueue<WorkItem>& queue, FinishCallback on_finish, Config config);

private:
    void registerAlgorithm(AlgorithmPtr algorithm);
    Result execute(const WorkItem& item);

    const TaskDevice device_;
    BQueue<WorkItem>& queue_;
    FinishCallback on_finish_;

    // 按声明的逆序析构，先释放算法及其模型，最后释放设备资源。
    BackendPtr backend_;
    std::unordered_map<TaskType, AlgorithmPtr> algorithms_;
};

} // namespace vvision
