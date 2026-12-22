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

    void bind(Device& device, TaskDevice type, const ExecutorFactory& factory);
    std::thread launch(std::function<void()> run);
    void drain();

    bool started_{false};

    BQueue<Frame> frames_;                          // 接受原始图像帧                            
    ISink::ContextQueue contexts_;                  // 取出计算完成的上下文，并输出
    Device cpu_;                                    // cpu 任务执行器
    Device npu_;                                    // npu 任务执行器
    Device gpu_;                                    // gpu 任务执行器
    std::unique_ptr<IScheduler> scheduler_;         // 任务调度器
    std::unique_ptr<ISource> source_;               // 原始图像源
    std::unique_ptr<ISink> sink_;                   // 结算帧输出
    // 运行线程
    std::thread source_thread_;
    std::thread scheduler_thread_;
    std::thread sink_thread_;
    // 并发保护
    std::atomic<bool> accepting_{false};
    std::mutex error_mutex_;
    // 差错控制
    std::exception_ptr error_;
};

} // namespace vvision
