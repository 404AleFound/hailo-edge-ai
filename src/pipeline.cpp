#include "pipeline/pipeline.hpp"
#include <stdexcept>
#include <utility>

namespace vvision {

Pipeline::Pipeline(std::size_t threads, std::size_t max_active,
                   std::size_t queue_capacity, Output output)
    : frame_queue_(queue_capacity), max_active_(max_active), output_(std::move(output)),
      executor_(scheduler_, threads, [this](const WorkItem& item, AlgorithmResult r) {
          onTaskFinished(item, std::move(r));
      })
{
    if (!max_active_ || !output_) throw std::invalid_argument("Missing capacity or output");
}

Pipeline::~Pipeline() { shutdown(); }

void Pipeline::registerAlgorithm(AlgorithmPtr algorithm)
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (running_ || stopped_) throw std::logic_error("Registration closed");
    executor_.registerAlgorithm(algorithm);
    registered_.insert(algorithm->taskType());
}

void Pipeline::start()
{
    std::lock_guard<std::mutex> lock(mutex_);
    if (running_ || stopped_) throw std::logic_error("Cannot restart pipeline");
    for (auto type : {TaskType::VehicleDetection, TaskType::VehicleTracking,
                      TaskType::PlateDetection, TaskType::PlateOCR,
                      TaskType::VehicleClassification, TaskType::ResultFusion}) {
        if (!registered_.count(type))
            executor_.registerAlgorithm(std::make_shared<MockAlgorithm>(type, 0));
    }
    executor_.start();
    running_ = true;
}

bool Pipeline::submitFrame(FramePtr frame)
{
    if (!frame) return false;
    std::lock_guard<std::mutex> lock(mutex_);
    if (!running_ || accepted_.count(frame->id)) return false;
    if (!frame_queue_.tryPush(Input{frame, Clock::now()})) return false;
    accepted_.insert(frame->id);
    admitLocked();
    return true;
}

void Pipeline::admitLocked()
{
    while (active_frames_.size() < max_active_) {
        auto input = frame_queue_.tryPop();
        if (!input) break;
        auto c = std::make_shared<FrameContext>(input->frame);
        c->enqueue_time = input->queued;
        c->start_time = Clock::now();
        builder_.buildInitial(*c);
        active_frames_.emplace(c->frame->id, Active{c, {}});
        submitReadyTasks(c, c->task_graph.collectReadyTasks());
    }
}

void Pipeline::submitReadyTasks(const FrameContextPtr& c, const std::vector<TaskId>& ids)
{
    for (auto id : ids) scheduler_.submit({c, id, Clock::now()});
}

void Pipeline::onTaskFinished(const WorkItem& item, AlgorithmResult result)
{
    auto c = item.context;
    auto& graph = c->task_graph;
    const auto id = c->frame->id;
    const bool detection = graph.getTask(item.task_id).value().type == TaskType::VehicleDetection;

    // 先建齐后继节点，再完成检测，防止遗漏新就绪的任务。
    if (detection) {
        if (result.success) builder_.expandAfterDetection(*c);
        else graph.seal();
    }

    FrameResult output{};
    {
        std::lock_guard<std::mutex> lock(mutex_);
        auto& active = active_frames_.at(id);
        if (result.success) {
            submitReadyTasks(c, graph.markCompleted(item.task_id));
        } else {
            graph.markFailed(item.task_id, result.error_message);
            if (active.error.empty())
                active.error = result.error_message.empty() ? "Algorithm failed" : result.error_message;
        }
        if (!graph.isFinished()) return;
        c->finish_time = Clock::now();
        output = {c, active.error.empty(), active.error};
        active_frames_.erase(id);
        admitLocked();
    }

    // 输出阶段不占用流水线锁，回调异常由 waitAll 转交给控制线程。
    std::exception_ptr error;
    try { output_(std::move(output)); }
    catch (...) { error = std::current_exception(); }
    std::lock_guard<std::mutex> lock(mutex_);
    if (error && !output_error_) output_error_ = error;
    accepted_.erase(id);
}

void Pipeline::waitAll()
{
    // 每次回调结束前已提交所有后继任务及下一批帧。
    executor_.waitAll();
    std::lock_guard<std::mutex> lock(mutex_);
    if (output_error_) std::rethrow_exception(std::exchange(output_error_, nullptr));
}

void Pipeline::shutdown()
{
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (stopped_) return;
        stopped_ = true;
        running_ = false;
        frame_queue_.close();
    }
    executor_.shutdown();
    scheduler_.shutdown();
}

} // namespace vvision
