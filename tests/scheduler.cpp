#include "scheduler/fifo_scheduler.hpp"
#include <algorithm>
#include <atomic>
#include <future>
#include <iostream>
#include <stdexcept>
#include <thread>

using namespace vvision;

namespace {
constexpr auto cpu = DeviceType::CPU;
constexpr auto npu = DeviceType::NPU;

#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(\
    std::to_string(__LINE__) + ": " #expr); } while (false)

FrameContextPtr frame(FrameId id)
{
    auto f = std::make_shared<Frame>();
    f->id = id;
    return std::make_shared<FrameContext>(f);
}

void add(const FrameContextPtr& c, TaskId id, DeviceType device,
         TaskType type = TaskType::VehicleDetection)
{
    Task t;
    t.id = id;
    t.frame_id = c->frame->id;
    t.device = device;
    t.type = type;
    c->task_graph.addTask(t);
}

// 构造相互独立的就绪任务，由测试指定入队顺序。
FrameContextPtr ready(FrameId id)
{
    auto c = frame(id);
    add(c, 1, npu);
    add(c, 2, cpu, TaskType::VehicleTracking);
    add(c, 3, npu, TaskType::PlateDetection);
    c->task_graph.seal();
    c->task_graph.collectReadyTasks();
    return c;
}

void put(IScheduler& s, FrameContextPtr c, TaskId id)
{
    s.submit({c, id, Clock::now()});
}

WorkItem take(IScheduler& s, DeviceType device, FrameContextPtr c, TaskId id)
{
    auto item = s.tryNext(device);
    CHECK(item && item->context == c && item->task_id == id);
    return *item;
}

void emptyQueue()
{
    FIFOScheduler s;
    CHECK(!s.tryNext(cpu) && !s.tryNext(npu) && s.pendingCount() == 0);
}

void single()
{
    FIFOScheduler s;
    auto c = ready(1);
    auto time = Clock::now();
    s.submit({c, 1, time});
    CHECK(s.pendingCount() == 1);
    CHECK(take(s, npu, c, 1).ready_time == time);
    CHECK(!s.tryNext(npu) && s.pendingCount() == 0);
}

void fifo()
{
    FIFOScheduler s;
    auto c = ready(1);
    put(s, c, 3);
    put(s, c, 1);
    take(s, npu, c, 3);
    take(s, npu, c, 1);
}

void devices()
{
    FIFOScheduler s;
    auto c = ready(1);
    put(s, c, 1);
    put(s, c, 2);
    CHECK(!s.tryNext(DeviceType::GPU));
    take(s, cpu, c, 2);
    CHECK(!s.tryNext(cpu));
    take(s, npu, c, 1);
}

void mixedFrames()
{
    FIFOScheduler s;
    auto a = ready(10), b = ready(11);
    put(s, a, 1);
    put(s, b, 1);
    put(s, a, 3);
    take(s, npu, a, 1);
    take(s, npu, b, 1);
    take(s, npu, a, 3);
}

void cancellation()
{
    FIFOScheduler s;
    auto a = ready(10), b = ready(11);
    for (auto c : {a,b}) {
        put(s, c, 1);
        put(s, c, 2);
        put(s, c, 3);
    }
    s.cancelFrame(10);
    CHECK(s.pendingCount() == 3);
    // 已排队的节点也可能被任务图取消。
    b->task_graph.cancelTask(1);
    take(s, npu, b, 3);
    b->cancelled.store(true);
    CHECK(!s.tryNext(cpu) && s.pendingCount() == 0);
}

template<class Error, class F>
void expectError(F action)
{
    try { action(); }
    catch (const Error&) { return; }
    throw std::runtime_error("Expected exception");
}

void invalid()
{
    FIFOScheduler s;
    auto c = frame(1);
    add(c, 1, npu);
    expectError<std::invalid_argument>([&]{ put(s, nullptr, 1); });
    expectError<std::invalid_argument>([&]{ put(s, c, 99); });
    expectError<std::logic_error>([&]{ put(s, c, 1); });
    CHECK(s.pendingCount() == 0);
}

void duplicate()
{
    FIFOScheduler s;
    auto c = ready(1);
    put(s, c, 1);
    put(s, c, 1);
    CHECK(s.pendingCount() == 1);
    take(s, npu, c, 1);
    CHECK(!s.tryNext(npu));
}

// 两个生产者和两个消费者共享 NPU 队列，检查每帧恰好取出一次。
void concurrent()
{
    FIFOScheduler s;
    std::atomic<bool> done{false};
    auto produce = [&](int start) {
        for (int i = start; i < 400; i += 2) put(s, ready(i), 1);
    };
    auto consume = [&] {
        std::vector<FrameId> ids;
        while (!done.load() || s.pendingCount()) {
            if (auto item = s.tryNext(npu)) ids.push_back(item->context->frame->id);
            else std::this_thread::yield();
        }
        return ids;
    };
    auto a = std::async(std::launch::async, produce, 0);
    auto b = std::async(std::launch::async, produce, 1);
    auto x = std::async(std::launch::async, consume);
    auto y = std::async(std::launch::async, consume);
    a.wait();
    b.wait();
    done.store(true);
    a.get();
    b.get();
    auto ids = x.get(), rest = y.get();
    ids.insert(ids.end(), rest.begin(), rest.end());
    std::sort(ids.begin(), ids.end());
    CHECK(ids.size() == 400 && s.pendingCount() == 0);
    for (FrameId i = 0; i < ids.size(); ++i) CHECK(ids[i] == i);
}

// 模拟 Pipeline：检测后扩图，追踪和 OCR 都完成才允许融合。
void pipeline()
{
    FIFOScheduler s;
    auto c = frame(100);
    auto& g = c->task_graph;
    auto publish = [&](const std::vector<TaskId>& ids) {
        for (auto id : ids) put(s, c, id);
    };
    auto finish = [&](const WorkItem& item) {
        publish(g.markCompleted(item.task_id));
        s.onTaskFinished(item, 1.0);
    };
    auto execute = [&](DeviceType device, TaskId id) {
        auto item = take(s, device, c, id);
        CHECK(g.markRunning(id));
        finish(item);
    };

    add(c, 1, npu);
    publish(g.collectReadyTasks());
    auto detection = take(s, npu, c, 1);
    CHECK(g.markRunning(1));
    add(c, 2, cpu, TaskType::VehicleTracking);
    add(c, 3, npu, TaskType::PlateDetection);
    add(c, 4, npu, TaskType::PlateOCR);
    add(c, 5, cpu, TaskType::ResultFusion);
    g.addDependency(1, 2);
    g.addDependency(1, 3);
    g.addDependency(3, 4);
    g.addDependency(2, 5);
    g.addDependency(4, 5);
    g.seal();
    finish(detection);
    CHECK(s.pendingCount() == 2);
    execute(cpu, 2);
    CHECK(!s.tryNext(cpu));
    execute(npu, 3);
    CHECK(!s.tryNext(cpu));
    execute(npu, 4);
    execute(cpu, 5);
    CHECK(g.isFinished() && s.pendingCount() == 0);
}

// 模拟执行器拒绝接收，任务保持 Ready 并回到队尾。
void retry()
{
    FIFOScheduler s;
    auto c = ready(1);
    put(s, c, 1);
    put(s, c, 3);
    auto item = take(s, npu, c, 1);
    CHECK(c->task_graph.getTask(1).value().state == TaskState::Ready);
    s.submit(item);
    take(s, npu, c, 3);
    take(s, npu, c, 1);
    CHECK(s.pendingCount() == 0);
}
} // namespace

int main(int argc, char** argv)
{
    int failures = 0, selected = 0;
    auto run = [&](std::string id, auto test) {
        if (argc > 1 && id != argv[1]) return;
        ++selected;
        try {
            test();
            std::cout << "[PASS] " << id << '\n';
        } catch (const std::exception& e) {
            ++failures;
            std::cerr << "[FAIL] " << id << " " << e.what() << '\n';
        }
    };
    run("S01", emptyQueue);
    run("S02", single);
    run("S03", fifo);
    run("S04", devices);
    run("S05", mixedFrames);
    run("S06", cancellation);
    run("S07", invalid);
    run("S08", duplicate);
    run("S09", concurrent);
    run("S10", pipeline);
    run("S11", retry);
    return failures || !selected;
}
