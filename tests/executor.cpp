#include "executor/cpu_executor.hpp"
#include "scheduler/fifo_scheduler.hpp"
#include <future>
#include <iostream>
#include <stdexcept>

using namespace vvision;
using namespace std::chrono_literals;
#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(#expr); } while(false)

namespace {
constexpr auto detect = TaskType::VehicleDetection;
constexpr auto cpu = DeviceType::CPU;

FrameContextPtr context()
{
    return std::make_shared<FrameContext>(std::make_shared<Frame>());
}

void add(FrameContextPtr c, TaskId id, TaskType type = detect, DeviceType d = cpu)
{
    Task t;
    t.id = id;
    t.type = type;
    t.device = d;
    c->task_graph.addTask(t);
}

void publish(IScheduler& s, FrameContextPtr c)
{
    c->task_graph.seal();
    for (auto id : c->task_graph.collectReadyTasks()) s.submit({c,id,Clock::now()});
}

// 模拟 Pipeline 的完成回调。
void finish(IScheduler& s, const WorkItem& item, const AlgorithmResult& result)
{
    auto& g = item.context->task_graph;
    if (!result.success) {
        g.markFailed(item.task_id, result.error_message);
        return;
    }
    for (auto id : g.markCompleted(item.task_id))
        s.submit({item.context,id,Clock::now()});
}

void chain()
{
    FIFOScheduler s;
    auto c = context();
    add(c,1);
    add(c,2);
    add(c,3,detect,DeviceType::NPU);
    c->task_graph.addDependency(1,2);
    std::atomic<int> calls{0};
    CPUExecutor pool(s,3,[&](const WorkItem& w, AlgorithmResult r){
        ++calls;
        finish(s,w,r);
    });
    pool.registerAlgorithm(std::make_shared<MockAlgorithm>(detect,1));
    pool.start();
    publish(s,c);
    pool.waitAll();
    CHECK(calls==2 && c->task_graph.getTask(2).value().state==TaskState::Completed);
    pool.shutdown();
    pool.shutdown();
    CHECK(s.tryNext(DeviceType::NPU).value().task_id==3);
    CHECK(!s.waitNext(cpu));
}

// 用同步屏障验证两个线程确实并行，回调未返回前不能判定空闲。
void parallel()
{
    FIFOScheduler s;
    auto c = context();
    for (int i=1; i<=100; ++i) add(c,i);
    std::atomic<int> calls{0};
    std::promise<void> both, release;
    auto gate = release.get_future().share();
    CPUExecutor pool(s,2,[&](const WorkItem& w, AlgorithmResult r){
        if (++calls==2) both.set_value();
        gate.wait();
        finish(s,w,r);
    });
    pool.registerAlgorithm(std::make_shared<MockAlgorithm>(detect,0));
    pool.start();
    publish(s,c);
    auto concurrent = both.get_future().wait_for(2s);
    auto pending = s.pendingCount();
    auto waiter = std::async(std::launch::async,[&]{ pool.waitAll(); });
    auto status = waiter.wait_for(30ms);
    release.set_value();
    waiter.get();
    CHECK(concurrent==std::future_status::ready && pending==98);
    CHECK(status==std::future_status::timeout);
    CHECK(calls==100 && c->task_graph.isFinished());
}

struct Throwing final : IAlgorithm {
    bool initialize() override { return true; }
    TaskType taskType() const override { return TaskType::PlateOCR; }
    void shutdown() override {}
    AlgorithmResult execute(const Task&,FrameContext&) override {
        throw std::runtime_error("algorithm error");
    }
};

void failures()
{
    FIFOScheduler s;
    auto c = context();
    add(c,1);
    add(c,2,TaskType::PlateOCR);
    add(c,3,TaskType::VehicleTracking);
    add(c,4);
    auto cancelled = context();
    add(cancelled,10);
    publish(s,cancelled);
    cancelled->task_graph.cancelTask(10);
    std::atomic<int> calls{0};
    CPUExecutor pool(s,1,[&](const WorkItem& w, AlgorithmResult r){
        ++calls;
        if (w.task_id==4) throw std::runtime_error("callback error");
        finish(s,w,r);
    });
    pool.registerAlgorithm(std::make_shared<MockAlgorithm>(detect,0,true));
    pool.registerAlgorithm(std::make_shared<Throwing>());
    pool.start();
    publish(s,c);
    pool.shutdown();
    CHECK(calls==4 && c->task_graph.isFinished());
    for (int i=1; i<=4; ++i)
        CHECK(c->task_graph.getTask(i).value().state==TaskState::Failed);
}

void lifecycle()
{
    FIFOScheduler s;
    auto done = [](const WorkItem&, AlgorithmResult){};
    try { CPUExecutor invalid(s,0,done); CHECK(false); }
    catch (const std::invalid_argument&) {}
    CPUExecutor pool(s,3,done);
    auto a = std::make_shared<MockAlgorithm>(detect,0);
    pool.registerAlgorithm(a);
    try { pool.registerAlgorithm(a); CHECK(false); }
    catch (const std::invalid_argument&) {}
    pool.start();
    pool.shutdown();
    auto blocked = std::async(std::launch::async,[&]{return s.waitNext(DeviceType::NPU);});
    s.shutdown();
    CHECK(!blocked.get());
}
} // namespace

int main()
{
    lifecycle();
    chain();
    parallel();
    failures();
    std::cout << "CPUExecutor tests passed\n";
}
