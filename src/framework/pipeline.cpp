#include "framework/pipeline.hpp"

#include <exception>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace vvision {

namespace {

// 只在 catch 中调用。保留首个异常供控制线程转抛，当前异常用于结算故障设备的任务。
std::exception_ptr
recordWorkerError(std::mutex& mutex, std::exception_ptr& first)
{
    const auto error = std::current_exception();
    std::lock_guard guard(mutex);
    if (!first)
        first = error;
    return error;
}

void
joinIfStarted(std::thread& worker)
{
    if (worker.joinable())
        worker.join();
}

} // namespace

// =============================================================================================
// 组件装配
// =============================================================================================

Pipeline::Pipeline(const Config& config)
    : frames_(config.input_capacity),
      contexts_(config.context_capacity),
      cpu_(config.device_capacity),
      npu_(config.device_capacity),
      gpu_(config.device_capacity),
      scheduler_(frames_, contexts_, cpu_.queue, npu_.queue, gpu_.queue,
                 config.callbacks_factory, config.policy)
{
    if (!config.sink)
        throw std::invalid_argument("Pipeline requires a sink factory");

    sink_ = config.sink(contexts_);
    if (!sink_)
        throw std::invalid_argument("Sink factory returned null");

    if (config.source) {
        source_ = config.source(frames_);
        if (!source_)
            throw std::invalid_argument("Source factory returned null");
    }

    bind(cpu_, TaskDevice::CPU, config.cpu);
    bind(npu_, TaskDevice::NPU, config.npu);
    bind(gpu_, TaskDevice::GPU, config.gpu);
}

Pipeline::~Pipeline()
{
    // 析构只负责回收线程，工作线程的异常由 waitAll() 或 shutdown() 转抛。
    if (started_) {
        requestStop();
        drain();
    }
}

void
Pipeline::bind(Device& device, TaskDevice type, const ExecutorFactory& factory)
{
    if (!factory) {
        // 未启用的设备拒绝入队，Scheduler 负责取消任务并派发可能的后继。
        device.queue.close();
        return;
    }

    auto executor = factory(
        device.queue,
        [this](const WorkItem& item) {
            return scheduler_.onTaskStarted(item);
        },
        [this](const WorkItem& item, Result result) {
            scheduler_.onTaskFinished(item, std::move(result));
        });
    if (!executor)
        throw std::invalid_argument("Executor factory returned null");
    if (executor->device() != type)
        throw std::invalid_argument("Executor does not match device queue");

    device.executor = std::move(executor);
}

// =============================================================================================
// 线程启动与输入
// =============================================================================================

std::thread
Pipeline::launch(std::function<void()> run)
{
    return std::thread([this, run = std::move(run)] {
        try {
            run();
        } catch (...) {
            recordWorkerError(error_mutex_, error_);
            // 工作线程只能请求停止，由控制线程统一回收，避免等待自身退出。
            requestStop();
        }
    });
}

void
Pipeline::start()
{
    if (started_)
        throw std::logic_error("Pipeline cannot be restarted");
    started_ = true;

    try {
        // 所有消费者启动后才允许输入。按值捕获设备指针，避免引用循环变量。
        for (auto* device : {&cpu_, &npu_, &gpu_}) {
            if (!device->executor)
                continue;

            device->worker = launch([this, device] {
                try {
                    device->executor->run();
                } catch (...) {
                    const auto error = recordWorkerError(error_mutex_, error_);
                    device->queue.close();
                    requestStop();

                    // 设备已停止取任务。通过 Scheduler 结算积压任务，让失败回调仍能派生后继。
                    while (auto item = device->queue.tryPop())
                        scheduler_.onTaskFinished(*item, Result{EpOutput{}, error});
                }
            });
        }

        sink_thread_ = launch([this] { sink_->run(); });
        scheduler_thread_ = launch([this] { scheduler_.run(); });

        if (source_) {
            source_thread_ = launch([this] {
                source_->run();
                frames_.close();
            });
        } else {
            accepting_.store(true);
        }
    } catch (...) {
        // 创建线程失败时，已启动的消费者可能正阻塞在空队列上。
        requestStop();
        drain();
        throw;
    }
}

bool
Pipeline::submitFrame(Frame frame)
{
    if (!accepting_.load() || frame.image.empty())
        return false;

    // 停止请求可能与送帧并发，最终由输入队列在同一把锁下判定关闭和入队。
    return frames_.tryPush(std::move(frame));
}

// =============================================================================================
// 停止与排空
// =============================================================================================

void
Pipeline::requestStop() noexcept
{
    accepting_.store(false);
    if (source_)
        source_->requestStop();
    frames_.close();
}

void
Pipeline::drain()
{
    // 输入排空后，Scheduler 不再向 Sink 登记新的上下文。
    joinIfStarted(source_thread_);
    joinIfStarted(scheduler_thread_);
    contexts_.close();

    // Sink 等待已登记的上下文结算。此时设备仍需接收执行回调派生的后继任务。
    joinIfStarted(sink_thread_);

    for (auto* device : {&cpu_, &npu_, &gpu_})
        device->queue.close();
    for (auto* device : {&cpu_, &npu_, &gpu_})
        joinIfStarted(device->worker);
}

void
Pipeline::waitAll()
{
    if (!started_)
        return;

    // 手动模式由调用者结束输入，采集模式等待 Source 自然结束或收到停止请求。
    if (!source_)
        requestStop();
    drain();

    std::exception_ptr error;
    {
        std::lock_guard guard(error_mutex_);
        error = std::exchange(error_, nullptr);
    }
    if (error)
        std::rethrow_exception(error);
}

void
Pipeline::shutdown()
{
    if (!started_)
        return;

    if (source_)
        requestStop();
    waitAll();
}

} // namespace vvision
