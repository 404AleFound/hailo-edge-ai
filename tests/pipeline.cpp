#include "pipeline/pipeline.hpp"
#include <future>
#include <iostream>
#include <map>
#include <stdexcept>

using namespace vvision;
#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while (false)

namespace {
FramePtr frame(FrameId id)
{
    auto f = std::make_shared<Frame>();
    f->id = id;
    return f;
}

// 第一帧等待控制线程放行，使队列满和重复提交测试不依赖线程速度。
class Detector final : public IAlgorithm {
public:
    std::promise<void> release;
    bool initialize() override { return true; }
    TaskType taskType() const override { return TaskType::VehicleDetection; }
    void shutdown() override {}
    AlgorithmResult execute(const Task& t, FrameContext& c) override {
        if (t.frame_id == 0) release.get_future().wait();
        if (t.frame_id == 5) return {false, "Detection failed"};
        std::lock_guard<std::mutex> lock(c.result_mutex);
        for (VehicleId i = 0; i < t.frame_id % 3; ++i) {
            auto& car = c.vehicles[10+i];
            car.vehicle_id = 10+i;
        }
        return {true, {}};
    }
};

void multiFrame()
{
    std::map<FrameId,FrameResult> results;
    std::mutex mutex;
    int count = 0;
    Pipeline p(4, 3, 64, [&](FrameResult result) {
        std::lock_guard<std::mutex> lock(mutex);
        ++count;
        auto id = result.context->frame->id;
        results.emplace(id, std::move(result));
    });
    p.registerAlgorithm(std::make_shared<Detector>());
    p.start();
    for (int i=1; i<=60; ++i) CHECK(p.submitFrame(frame(i)));
    p.waitAll();
    CHECK(count==60 && results.size()==60);
    for (const auto& [id,r] : results) {
        const auto& c = *r.context;
        CHECK(c.task_graph.isFinished());
        CHECK(c.start_time && c.finish_time && c.enqueue_time <= *c.start_time &&
              *c.start_time <= *c.finish_time);
        if (id==5) {
            CHECK(!r.success && r.error=="Detection failed" && c.task_graph.size()==1);
            continue;
        }
        CHECK(r.success && c.vehicles.size()==id%3);
        CHECK(c.task_graph.size()==3+3*(id%3));
        for (TaskId i=1; i<=c.task_graph.size(); ++i) {
            auto t = c.task_graph.getTask(i).value();
            CHECK(t.state==TaskState::Completed && t.frame_id==id);
            if (i>=4) CHECK(t.vehicle_id.value()==10+(i-4)/3);
        }
    }
}

void capacity()
{
    std::atomic<int> outputs{0};
    Pipeline p(2,1,1,[&](FrameResult){ ++outputs; });
    auto detector = std::make_shared<Detector>();
    p.registerAlgorithm(detector);
    CHECK(!p.submitFrame(frame(0)));
    p.start();
    bool correct = p.submitFrame(frame(0)) && !p.submitFrame(frame(0)) &&
                   p.submitFrame(frame(1)) && !p.submitFrame(frame(2));
    detector->release.set_value();
    p.shutdown();
    p.shutdown();
    CHECK(correct && outputs==2 && !p.submitFrame(frame(3)));
}

void failure()
{
    FrameResult output{};
    Pipeline p(2,1,2,[&](FrameResult r){ output=std::move(r); });
    p.registerAlgorithm(std::make_shared<Detector>());
    p.registerAlgorithm(std::make_shared<MockAlgorithm>(TaskType::PlateDetection,0,true));
    p.start();
    CHECK(p.submitFrame(frame(1)));
    p.waitAll();
    CHECK(output.context && !output.success);
    const auto& graph = output.context->task_graph;
    CHECK(graph.isFinished() && graph.getTask(5).value().state==TaskState::Cancelled);
    CHECK(graph.getTask(3).value().state==TaskState::Cancelled);
    CHECK(graph.getTask(6).value().state==TaskState::Completed);
}
}

int main()
{
    multiFrame();
    capacity();
    failure();
    std::cout << "Pipeline tests passed\n";
}
