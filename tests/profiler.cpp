#include "profiler/profiler.hpp"
#include <algorithm>
#include <atomic>
#include <future>
#include <iostream>
#include <stdexcept>
#include <thread>

using namespace vvision;

#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(#expr); } while (false)

void testSnapshot()
{
    Profiler p;
    TaskMetrics task;
    task.frame_id = 10;
    task.task_id = 1;
    task.state = TaskState::Cancelled;
    p.recordTask(task);
    FrameMetrics frame;
    frame.frame_id = 10;
    frame.cancelled_count = 1;
    p.recordFrame(frame);
    SystemMetrics system;
    system.cpu_active = 0;
    p.recordSystem(system);

    auto copy = p.snapshot();
    copy.tasks.clear();
    auto batch = p.drain();
    CHECK(batch.tasks.size() == 1 && !batch.tasks.front().start_time);
    CHECK(batch.frames.size() == 1 && batch.frames.front().cancelled_count == 1);
    CHECK(batch.systems.size() == 1 && batch.systems.front().cpu_active == 0);
    CHECK(!batch.systems.front().npu_active);
    CHECK(p.snapshot().tasks.empty());
    p.recordFrame(frame);
    p.reset();
    CHECK(p.snapshot().frames.empty() && copy.frames.size() == 1);
}

// 四个生产者复用相同的帧内任务编号，验证分批取出时每条记录恰好出现一次。
void testConcurrentDrain()
{
    Profiler p(2048, 8);
    std::promise<void> start;
    auto gate = start.get_future().share();
    std::atomic<int> remaining{4};
    std::vector<std::thread> writers;
    for (int i = 0; i < 4; ++i) {
        writers.emplace_back([&, i] {
            gate.wait();
            for (int j = 0; j < 1000; ++j) {
                TaskMetrics t;
                t.frame_id = i * 1000 + j;
                t.task_id = 1;
                t.state = TaskState::Completed;
                p.recordTask(t);
                FrameMetrics f;
                f.frame_id = t.frame_id;
                f.success = true;
                p.recordFrame(f);
            }
            --remaining;
        });
    }
    std::vector<FrameId> tasks, frames;
    auto collect = [&] {
        auto batch = p.drain();
        for (const auto& t : batch.tasks) tasks.push_back(t.frame_id);
        for (const auto& f : batch.frames) frames.push_back(f.frame_id);
    };
    start.set_value();
    while (remaining.load()) {
        collect();
        std::this_thread::yield();
    }
    for (auto& writer : writers) writer.join();
    collect();
    std::sort(tasks.begin(), tasks.end());
    std::sort(frames.begin(), frames.end());
    CHECK(tasks.size() == 4000 && frames == tasks);
    for (FrameId i = 0; i < tasks.size(); ++i) CHECK(tasks[i] == i);
}

// 没有消费者时写满立即失败，旧记录保留，消费后可回绕复用。
void testCapacity()
{
    Profiler p(2, 1);
    for (int i = 0; i < 100; ++i) {
        CHECK(p.recordTask({}));
        CHECK(p.recordFrame({}));
        CHECK(!p.recordSystem({}));
        auto batch = p.drain();
        CHECK(batch.tasks.size() == 1 && batch.frames.size() == 1);
        CHECK(batch.systems.empty());
        CHECK(p.recordSystem({}));
        p.reset();
    }
    CHECK(p.droppedCount() == 100);
}

// 多线程争用同一个小缓冲区，核对成功与丢弃的总数。
void testOverload()
{
    Profiler p(7, 1);
    std::atomic<int> accepted{0};
    std::vector<std::thread> writers;
    for (int i = 0; i < 4; ++i)
        writers.emplace_back([&] {
            for (int j = 0; j < 10000; ++j)
                if (p.recordTask({})) ++accepted;
        });
    for (auto& w : writers) w.join();
    CHECK(accepted == 7);
    CHECK(p.drain().tasks.size() == 7);
    CHECK(p.droppedCount() == 39993);
}

int main()
{
    testCapacity();
    testOverload();
    testSnapshot();
    testConcurrentDrain();
    std::cout << "Profiler tests passed\n";
}
