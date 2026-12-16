#pragma once
#include "graph_builder.hpp"
#include "../core/bqueue.hpp"
#include "../executor/cpu_executor.hpp"
#include "../scheduler/fifo_scheduler.hpp"
#include <exception>
#include <unordered_set>

namespace vvision {

struct FrameResult {
    std::shared_ptr<const FrameContext> context;
    bool success;
    std::string error;
};

class Pipeline {
public:
    // 回调由工作线程并发调用，不能在回调中等待或关闭流水线。
    using Output = std::function<void(FrameResult)>;
    Pipeline(std::size_t threads, std::size_t max_active,
             std::size_t queue_capacity, Output output);
    ~Pipeline();

    // 启动前注册算法，未指定的任务类型使用零延时 MockAlgorithm。
    void registerAlgorithm(AlgorithmPtr algorithm);
    void start();
    // 输入满、重复帧号、未启动或停止后返回 false。
    bool submitFrame(FramePtr frame);
    void waitAll();
    void shutdown();

private:
    struct Input {
        FramePtr frame;
        TimePoint queued;
    };
    struct Active {
        FrameContextPtr context;
        std::string error;
    };

    // 持有 mutex_ 时从输入队列补充活跃帧。
    void admitLocked();
    void submitReadyTasks(const FrameContextPtr&, const std::vector<TaskId>&);
    void onTaskFinished(const WorkItem&, AlgorithmResult);

    std::mutex mutex_;
    BdQueue<Input> frame_queue_;
    const std::size_t max_active_;
    std::unordered_map<FrameId, Active> active_frames_;
    std::unordered_set<FrameId> accepted_;
    std::unordered_set<TaskType> registered_;
    bool running_ = false;
    bool stopped_ = false;
    std::exception_ptr output_error_;
    Output output_;
    GraphBuilder builder_;
    FIFOScheduler scheduler_;
    CPUExecutor executor_;
};

} // namespace vvision
