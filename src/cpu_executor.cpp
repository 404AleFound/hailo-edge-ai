#include "executor/cpu_executor.hpp"
#include <stdexcept>
#include <utility>

namespace vvision {

CPUExecutor::CPUExecutor(IScheduler& scheduler, std::size_t threads, Completion done)
    : scheduler_(scheduler), thread_count_(threads), done_(std::move(done))
{
    if (!threads || !done_) throw std::invalid_argument("Missing workers or completion callback");
}

CPUExecutor::~CPUExecutor() { shutdown(); }

void CPUExecutor::registerAlgorithm(AlgorithmPtr algorithm)
{
    if (stopped_ || !workers_.empty()) throw std::logic_error("Registration closed");
    if (!algorithm) throw std::invalid_argument("Missing algorithm");
    if (!algorithms_.emplace(algorithm->taskType(), algorithm).second)
        throw std::invalid_argument("Duplicate algorithm");
}

void CPUExecutor::start()
{
    if (stopped_ || !workers_.empty()) throw std::logic_error("Cannot restart executor");
    workers_.reserve(thread_count_);
    std::vector<AlgorithmPtr> initialized;
    initialized.reserve(algorithms_.size());
    try {
        for (auto& entry : algorithms_) {
            if (!entry.second->initialize()) throw std::runtime_error("Algorithm initialization failed");
            initialized.push_back(entry.second);
        }
        for (std::size_t i = 0; i < thread_count_; ++i)
            workers_.emplace_back(&CPUExecutor::workerLoop, this);
    } catch (...) {
        if (!workers_.empty()) scheduler_.closeDevice(DeviceType::CPU);
        for (auto& worker : workers_) worker.join();
        workers_.clear();
        stopped_ = true;
        for (auto& a : initialized) a->shutdown();
        throw;
    }
}

AlgorithmResult CPUExecutor::execute(const WorkItem& item)
{
    try {
        auto task = item.context->task_graph.getTask(item.task_id);
        if (!task) return {false, "Unknown task"};
        if (item.context->cancelled.load()) return {false, "Frame cancelled"};
        auto it = algorithms_.find(task->type);
        if (it == algorithms_.end()) return {false, "Unregistered CPU algorithm"};
        return it->second->execute(*task, *item.context);
    } catch (const std::exception& e) {
        return {false, e.what()};
    } catch (...) {
        return {false, "Unknown algorithm exception"};
    }
}

void CPUExecutor::workerLoop()
{
    // 空闲时阻塞在调度器内，队列关闭并取空后退出。
    while (auto item = scheduler_.waitNext(DeviceType::CPU)) {
        auto& graph = item->context->task_graph;
        try {
            if (graph.markRunning(item->task_id)) {
                auto start = Clock::now();
                auto result = execute(*item);
                double ms = std::chrono::duration<double, std::milli>(Clock::now()-start).count();
                // 回调负责更新任务图并提交新就绪的后继任务。
                done_(*item, std::move(result));
                scheduler_.onTaskFinished(*item, ms);
            }
        } catch (...) {
            graph.markFailed(item->task_id, "Completion callback failed");
        }
        scheduler_.workerDone(DeviceType::CPU);
    }
}

void CPUExecutor::waitAll()
{
    if (!workers_.empty()) scheduler_.waitIdle(DeviceType::CPU);
}

void CPUExecutor::shutdown()
{
    if (stopped_) return;
    stopped_ = true;
    if (workers_.empty()) return;
    // 调用前应停止外部输入，等待回调产生的 CPU 后继任务执行完毕。
    waitAll();
    scheduler_.closeDevice(DeviceType::CPU);
    for (auto& worker : workers_) worker.join();
    workers_.clear();
    for (auto& entry : algorithms_) {
        try { entry.second->shutdown(); } catch (...) { /* 析构时继续释放其余算法 */ }
    }
}

} // namespace vvision
