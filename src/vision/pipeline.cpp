#include "vision/pipeline.hpp"
#include "vision/scheduler_fifo.hpp"

#include <stdexcept>
#include <utility>

namespace vvision {

Pipeline::Pipeline(const Config& config)
    : frames_(config.input_capacity), 
      contexts_(config.context_capacity),
      cpu_(config.device_capacity), 
      npu_(config.device_capacity), 
      gpu_(config.device_capacity),
      scheduler_(std::make_unique<FIFOScheduler>(frames_, contexts_, cpu_.queue, npu_.queue,
                                                gpu_.queue, config.graph_factory))
{
    if (!config.sink || !(sink_ = config.sink(contexts_)))
        throw std::invalid_argument("Pipeline requires a sink");

    if (config.source && !(source_ = config.source(frames_)))
        throw std::invalid_argument("Source factory returned null");

    bind(cpu_, TaskDevice::CPU, config.cpu);
    bind(npu_, TaskDevice::NPU, config.npu);
    bind(gpu_, TaskDevice::GPU, config.gpu);
}

Pipeline::~Pipeline()
{
    requestStop();
    drain();
}

void Pipeline::bind(Device& device, TaskDevice type, const ExecutorFactory& factory)
{
    if (!factory) {
        // 未启用的设备立即拒收，交给 Scheduler 结算为 Cancelled。
        device.queue.close();
        return;
    }
    device.executor = factory(device.queue, [this](const WorkItem& item, Result result) {
        scheduler_->onTaskFinished(item, std::move(result));
    });
    if (!device.executor)
        throw std::invalid_argument("Executor factory returned null");
    if (device.executor->device() != type)
        throw std::invalid_argument("Executor does not match device queue");
}

std::thread Pipeline::launch(std::function<void()> run)
{
    return std::thread([this, run = std::move(run)] {
        try {
            run();
        } catch (...) {
            {
                std::lock_guard lock(error_mutex_);
                if (!error_)
                    error_ = std::current_exception();
            }
            requestStop();
        }
    });
}

void Pipeline::start()
{
    if (started_)
        throw std::logic_error("Pipeline cannot be restarted");
    started_ = true;
    try {
        // 先启动消费者，最后才让上游写入，部分启动失败时也能安全回收。
        for (auto* device : {&cpu_, &npu_, &gpu_}) {
            if (device->executor)
                device->worker = launch([device] { device->executor->run(); });
        }
        sink_thread_ = launch([this] { sink_->run(); });
        scheduler_thread_ = launch([this] { scheduler_->run(); });
        // 如果未配置 Source，允许外部通过 submitFrame() 主动生成虚拟帧
        if (source_)
            source_thread_ = launch([this] { source_->run(); frames_.close(); });
        else
            accepting_.store(true);
    } catch (...) {
        requestStop();
        drain();
        throw;
    }
}

bool Pipeline::submitFrame(Frame frame)
{
    return accepting_.load() && !frame.image.empty() && frames_.tryPush(std::move(frame));
}

void Pipeline::requestStop() noexcept
{
    accepting_.store(false);
    if (source_)
        source_->requestStop();
    frames_.close();
}

void Pipeline::drain()
{
    if (source_thread_.joinable())
        source_thread_.join();
    if (scheduler_thread_.joinable())
        scheduler_thread_.join();

    // 不会再登记新帧。Sink 仍在等待的帧可能通过回调派生 OCR 等后继任务。
    contexts_.close();
    if (sink_thread_.joinable())
        sink_thread_.join();

    for (auto* device : {&cpu_, &npu_, &gpu_})
        device->queue.close();
    for (auto* device : {&cpu_, &npu_, &gpu_}) {
        if (device->worker.joinable())
            device->worker.join();
    }
}

void Pipeline::waitAll()
{
    if (!started_)
        return;
    if (!source_)
        requestStop();
    drain();
    if (auto error = std::exchange(error_, nullptr))
        std::rethrow_exception(error);
}

void Pipeline::shutdown()
{
    if (!started_)
        return;
    requestStop();
    waitAll();
}

} // namespace vvision
