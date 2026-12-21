#pragma once

#include "core/iexecutor.hpp"
#include "core/ischeduler.hpp"
#include "core/isink.hpp"
#include "core/isource.hpp"

#include <atomic>
#include <cstddef>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>

namespace vvision {

class Pipeline final {
public:
    using ExecutorFactory = std::function<std::unique_ptr<IExecutor>(
        BQueue<WorkItem>&, IExecutor::FinishCallback)>;

    struct Config {
        std::size_t input_capacity{8};
        std::size_t context_capacity{8};
        std::size_t device_capacity{32};
        // 不提供 Source 时，由调用者通过 submitFrame 送帧。
        std::function<std::unique_ptr<ISource>(BQueue<Frame>&)> source;
        std::function<std::unique_ptr<ISink>(ISink::ContextQueue&)> sink;
        ExecutorFactory cpu, npu, gpu;
        IScheduler::GraphFactory graph_factory;                // 每帧创建一个任务图，默认为车辆识别图
    };

    explicit Pipeline(const Config& config);
    ~Pipeline();
    Pipeline(const Pipeline&) = delete;
    Pipeline& operator=(const Pipeline&) = delete;

    // 单次运行。start、waitAll、shutdown 和析构由同一控制线程串行调用。
    void start();
    // 仅手动输入模式；空帧、队列满或停止后返回 false。复用像素缓冲前需深拷贝。
    bool submitFrame(Frame frame);
    // 可从其他线程调用。停止采集并关闭输入，不丢弃已排队的帧。
    void requestStop() noexcept;
    // 等待 Source 到达 EOF；手动模式结束输入。排空后转抛首个线程异常。
    void waitAll();
    void shutdown();

private:
    struct Device {
        explicit Device(std::size_t capacity) : queue(capacity) {}
        BQueue<WorkItem> queue;
        std::unique_ptr<IExecutor> executor;
        std::thread worker;
    };

    void bind(Device& device, const ExecutorFactory& factory);
    std::thread launch(std::function<void()> run);
    void drain();

    BQueue<Frame> frames_;
    ISink::ContextQueue contexts_;
    Device cpu_, npu_, gpu_;
    std::unique_ptr<IScheduler> scheduler_;
    std::unique_ptr<ISource> source_;
    std::unique_ptr<ISink> sink_;
    std::thread source_thread_, scheduler_thread_, sink_thread_;
    std::atomic<bool> accepting_{false};
    bool started_{false};
    std::mutex error_mutex_;
    std::exception_ptr error_;
};

} // namespace vvision
