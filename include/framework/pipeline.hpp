#pragma once

#include "common/bqueue.hpp"
#include "common/types.hpp"
#include "executor/executor.hpp"
#include "framework/scheduler.hpp"
#include "framework/scheduling.hpp"
#include "framework/task.hpp"
#include "io/sink.hpp"
#include "io/source.hpp"

#include <atomic>
#include <cstddef>
#include <exception>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>

namespace vvision {

// Pipeline 持有各级队列，负责装配组件、绑定执行回调和管理工作线程。
class Pipeline final {
public:
    using SourceFactory   = std::function<std::unique_ptr<Source>(BQueue<Frame>&)>;
    using SinkFactory     = std::function<std::unique_ptr<Sink>(Sink::ContextQueue&)>;
    using ExecutorFactory = std::function<std::unique_ptr<Executor>(
        BQueue<WorkItem>&, Executor::StartCallback, Executor::FinishCallback)>;

    struct Config {
        std::size_t input_capacity{8};       // 待调度的输入帧数上限
        std::size_t context_capacity{8};     // 等待 Sink 取出的上下文数上限
        std::size_t device_capacity{32};     // 每台设备可缓存的任务数，不含正在执行的任务

        SourceFactory source;               // 留空时由调用者通过 submitFrame 送帧
        SinkFactory   sink;                 // 必填，按上下文登记顺序消费结果

        // 未配置执行器的设备在启动前关闭队列，提交到该设备的任务由 Scheduler 取消。
        ExecutorFactory cpu;
        ExecutorFactory npu;
        ExecutorFactory gpu;

        TaskCallbacksFactory callbacks_factory;  // 必填，为每帧生成任务回调
        SchedulePolicy       policy;             // 必填，选择指定设备的就绪任务
    };

    explicit Pipeline(const Config& config);
    ~Pipeline();
    Pipeline(const Pipeline&) = delete;
    Pipeline(Pipeline&&) = delete;
    Pipeline& operator=(const Pipeline&) = delete;
    Pipeline& operator=(Pipeline&&) = delete;

    // 单次运行。start、waitAll、shutdown 和析构由同一控制线程串行调用。
    void start();
    // 仅手动输入模式可用。空帧、队列满或停止后返回 false。复用像素缓冲前需深拷贝。
    bool submitFrame(Frame frame);
    // 可从其他线程调用。停止采集并关闭输入，不丢弃已排队的帧。
    void requestStop() noexcept;
    // 等待 Source 到达 EOF，手动模式下结束输入。排空后转抛首个线程异常。
    void waitAll();
    // 主动请求停止并等待流水线排空。
    void shutdown();

private:
    struct Device {
        explicit Device(std::size_t capacity) : queue(capacity) {}

        BQueue<WorkItem>          queue;
        std::unique_ptr<Executor> executor;
        std::thread               worker;
    };

    void bind(Device& device, TaskDevice type, const ExecutorFactory& factory);
    std::thread launch(std::function<void()> run);
    // Scheduler 输入线程退出后，Executor 仍可通过回调派生任务，须等 Sink 排空再关闭设备队列。
    void drain();

    // Scheduler 引用以下五个队列，队列须先于 Scheduler 构造并晚于它析构。
    BQueue<Frame>       frames_;
    Sink::ContextQueue  contexts_;
    Device              cpu_;
    Device              npu_;
    Device              gpu_;

    Scheduler               scheduler_;
    std::unique_ptr<Source> source_;
    std::unique_ptr<Sink>   sink_;

    std::thread source_thread_;
    std::thread scheduler_thread_;
    std::thread sink_thread_;

    bool               started_{false};      // 仅控制线程访问，限制为单次启动
    std::atomic<bool>  accepting_{false};    // 是否允许手动送帧
    std::mutex         error_mutex_;
    std::exception_ptr error_;               // 保留首个工作线程异常
};

} // namespace vvision
