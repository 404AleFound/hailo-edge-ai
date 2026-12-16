#include "core/bqueue.hpp"
#include <memory>
#include "core/task.hpp"
#include <algorithm>
#include <future>
#include <iostream>
#include <stdexcept>
#include <thread>

using namespace vvision;
using Ids = std::vector<TaskId>;

#define CHECK(expr) do { if (!(expr)) throw std::runtime_error(\
    std::to_string(__LINE__) + ": " #expr); } while (false)

template<class Exception, class F>
void expectThrow(F action)
{
    try { action(); }
    catch (const Exception&) { return; }
    throw std::runtime_error("Expected exception");
}

void add(TaskGraph& g, TaskId id)
{
    Task task;
    task.id = id;
    g.addTask(task);
}

void buildGraph(TaskGraph& g)
{
    for (TaskId i = 1; i <= 6; ++i) add(g, i);
    // 检测后分三路，车牌检测完成后才能执行 OCR。
    for (auto child : {2,3,4}) g.addDependency(1, child);
    g.addDependency(3, 5);
    for (auto parent : {2,4,5}) g.addDependency(parent, 6);
}

// 新节点不能带入外部维护的状态或依赖。
void testFreshTask()
{
    TaskGraph g;
    for (int i = 0; i < 5; ++i) {
        Task t;
        t.id = 1;
        switch (i) {
            case 0: t.state = TaskState::Running; break;
            case 1: t.dependencies.push_back(2); break;
            case 2: t.successors.push_back(2); break;
            case 3: t.remaining_dependencies = 1; break;
            case 4: t.error_message = "old error"; break;
        }
        expectThrow<std::invalid_argument>([&]{ g.addTask(t); });
        CHECK(g.size() == 0);
    }
}

// 修改查询得到的副本不应改变图内节点。
void testSnapshot()
{
    TaskGraph g;
    buildGraph(g);
    auto snapshot = g.getTask(3);
    CHECK(snapshot.has_value());
    snapshot->state = TaskState::Completed;
    snapshot->dependencies.clear();
    CHECK(g.getTask(3)->state == TaskState::Pending);
    CHECK(g.getTask(3)->dependencies == Ids{1});
}

// 车辆检测先完成，随后根据车辆数扩图。封闭前不能回收该帧。
void testDetectionExpansion()
{
    for (int count : {0, 1, 2}) {
        TaskGraph g;
        add(g, 1);
        CHECK(g.collectReadyTasks() == Ids{1});
        CHECK(g.markRunning(1));
        CHECK(g.markCompleted(1).empty());
        CHECK(!g.isFinished());

        auto node = [&](TaskId id, TaskType type, std::optional<VehicleId> vehicle) {
            Task t;
            t.id = id;
            t.type = type;
            t.vehicle_id = vehicle;
            g.addTask(t);
        };
        node(2, TaskType::VehicleTracking, std::nullopt);
        node(3, TaskType::ResultFusion, std::nullopt);
        g.addDependency(1, 2);
        g.addDependency(2, 3);
        Ids expected{2};
        for (int i = 0; i < count; ++i) {
            TaskId plate = 4 + 3*i;
            node(plate, TaskType::PlateDetection, i);
            node(plate+1, TaskType::PlateOCR, i);
            node(plate+2, TaskType::VehicleClassification, i);
            g.addDependency(1, plate);
            g.addDependency(1, plate+2);
            g.addDependency(plate, plate+1);
            g.addDependency(plate+1, 3);
            g.addDependency(plate+2, 3);
            expected.push_back(plate);
            expected.push_back(plate+2);
        }
        g.seal();
        auto ready = g.collectReadyTasks();
        std::sort(ready.begin(), ready.end());
        CHECK(ready == expected);
        for (auto id : ready) {
            CHECK(g.markRunning(id));
            auto next = g.markCompleted(id);
            if (g.getTask(id)->type == TaskType::PlateDetection) {
                CHECK(next == Ids{id+1});
                CHECK(g.getTask(id+1)->vehicle_id == g.getTask(id)->vehicle_id);
            } else {
                CHECK(next == (count ? Ids{} : Ids{3}));
            }
        }
        for (int i = 0; i < count; ++i) {
            TaskId ocr = 5 + 3*i;
            CHECK(g.markRunning(ocr));
            CHECK(g.markCompleted(ocr) == (i+1 == count ? Ids{3} : Ids{}));
        }
        CHECK(!g.isFinished());
        CHECK(g.markRunning(3));
        CHECK(g.markCompleted(3).empty());
        CHECK(g.isFinished());
    }
}

// 根节点失败后，重复或迟到的回调不能覆盖首次失败原因。
void testRootFailure()
{
    TaskGraph g;
    buildGraph(g);
    g.collectReadyTasks();
    CHECK(g.markRunning(1));
    g.markFailed(1, "detector failed");
    g.markFailed(1, "late failure");
    g.cancelTask(1);
    CHECK(g.markCompleted(1).empty());
    CHECK(g.getTask(1)->error_message == "detector failed");
    CHECK(g.getTask(1)->state == TaskState::Failed);
    for (TaskId i = 2; i <= 6; ++i)
        CHECK(g.getTask(i)->state == TaskState::Cancelled);
    CHECK(g.collectReadyTasks().empty());
    CHECK(!g.isFinished());
    g.seal();
    g.seal();
    CHECK(g.isFinished());
}

void testConstruction()
{
    TaskGraph g;
    buildGraph(g);
    CHECK(g.size() == 6 && !g.getTask(9));
    CHECK(g.getTask(6)->remaining_dependencies == 3);
    CHECK(g.getTask(3)->successors == Ids{5});
    CHECK(g.getTask(5)->dependencies == Ids{3});
    expectThrow<std::invalid_argument>([&]{ add(g, 1); });
    expectThrow<std::invalid_argument>([&]{ g.addDependency(1,2); });
    expectThrow<std::invalid_argument>([&]{ g.addDependency(1,1); });
    expectThrow<std::invalid_argument>([&]{ g.addDependency(6,1); });
    expectThrow<std::out_of_range>([&]{ g.addDependency(1,9); });
    CHECK(g.getTask(1)->dependencies.empty());
    CHECK(g.getTask(2)->remaining_dependencies == 1);
}

void testTopology()
{
    TaskGraph g;
    buildGraph(g);
    g.seal();
    CHECK(!g.markRunning(2));
    CHECK(g.collectReadyTasks() == Ids{1});
    CHECK(g.collectReadyTasks().empty());
    CHECK(g.markCompleted(1).empty());
    auto finish = [&](TaskId id) {
        CHECK(g.markRunning(id));
        CHECK(!g.markRunning(id));
        return g.markCompleted(id);
    };
    auto ready = finish(1);
    std::sort(ready.begin(), ready.end());
    CHECK(ready == Ids({2,3,4}));
    CHECK(finish(3) == Ids{5});
    CHECK(finish(2).empty());
    CHECK(g.markCompleted(2).empty());
    CHECK(finish(4).empty());
    CHECK(g.getTask(6)->remaining_dependencies == 1);
    CHECK(finish(5) == Ids{6});
    CHECK(!g.isFinished());
    CHECK(finish(6).empty() && g.isFinished());
}

void testFailure()
{
    TaskGraph g;
    buildGraph(g);
    g.seal();
    g.collectReadyTasks();
    CHECK(g.markRunning(1));
    g.markCompleted(1);
    CHECK(g.markRunning(3));
    g.markFailed(3, "OCR input missing");
    CHECK(g.getTask(3)->state == TaskState::Failed);
    CHECK(g.getTask(3)->error_message == "OCR input missing");
    CHECK(g.getTask(5)->state == TaskState::Cancelled);
    CHECK(g.getTask(6)->state == TaskState::Cancelled);
    for (auto id : {2,4}) {
        CHECK(g.markRunning(id));
        CHECK(g.markCompleted(id).empty());
    }
    CHECK(g.isFinished());
}

void testCancellation()
{
    TaskGraph g;
    buildGraph(g);
    g.seal();
    g.collectReadyTasks();
    CHECK(g.markRunning(1));
    g.cancelTask(1);
    g.cancelTask(1);
    CHECK(g.markCompleted(1).empty());
    CHECK(g.isFinished());
    for (int i=1; i<=6; ++i) CHECK(g.getTask(i)->state == TaskState::Cancelled);
}

void testExpansion()
{
    TaskGraph g;
    CHECK(!g.isFinished());
    add(g,1);
    g.collectReadyTasks();
    CHECK(g.markRunning(1));
    add(g,2);
    g.addDependency(1,2);
    CHECK(g.markCompleted(1) == Ids{2});
    add(g,3);
    g.addDependency(1,3);
    expectThrow<std::logic_error>([&]{ g.addDependency(3,2); });
    CHECK(g.collectReadyTasks() == Ids{3});
    g.seal();
    expectThrow<std::logic_error>([&]{ add(g,4); });
    expectThrow<std::logic_error>([&]{ g.addDependency(2,3); });
    g.cancelTask(2);
    g.cancelTask(3);
    CHECK(g.isFinished());
    TaskGraph empty;
    empty.seal();
    CHECK(empty.isFinished());
}

void testConcurrency()
{
    // 同时释放三个前驱，只有一个线程能拿到汇合节点。
    for (int round=0; round<50; ++round) {
        TaskGraph g;
        for (int i=1; i<=4; ++i) add(g,i);
        for (int i=1; i<=3; ++i) g.addDependency(i,4);
        g.seal();
        for (auto id : g.collectReadyTasks()) CHECK(g.markRunning(id));
        std::promise<void> start;
        auto gate = start.get_future().share();
        std::vector<std::future<Ids>> workers;
        for (int i=1; i<=3; ++i)
            workers.push_back(std::async(std::launch::async, [&,i,gate] {
                gate.wait();
                CHECK(g.getTask(4)->remaining_dependencies <= 3);
                return g.markCompleted(i);
            }));
        start.set_value();
        int releases = 0;
        for (auto& w : workers) {
            auto result = w.get();
            CHECK(result.empty() || result == Ids{4});
            releases += result.size();
        }
        CHECK(releases == 1 && g.getTask(4)->remaining_dependencies == 0);
        auto other = std::async(std::launch::async, [&]{ return g.markRunning(4); });
        bool won = g.markRunning(4);
        CHECK(other.get() != won);
        g.markCompleted(4);
        CHECK(g.isFinished());
    }
}

using namespace std::chrono_literals;
using Queue = BdQueue<int>;

void testQueueConcurrent()
{
    // 每个消费者单独记录，线程退出后再合并检查。
    Queue q(100);
    std::vector<std::future<std::vector<int>>> readers;
    for (int i=0; i<3; ++i)
        readers.push_back(std::async(std::launch::async, [&] {
            std::vector<int> result;
            while (auto value = q.pop()) result.push_back(*value);
            return result;
        }));
    std::vector<std::thread> writers;
    for (int i=0; i<3; ++i)
        writers.emplace_back([&,i] {
            for (int j=0; j<10000; ++j) q.push(i*10000+j);
        });
    for (auto& writer : writers) writer.join();
    q.close();
    std::vector<int> all;
    for (auto& reader : readers) {
        auto values = reader.get();
        all.insert(all.end(), values.begin(), values.end());
    }
    std::sort(all.begin(), all.end());
    CHECK(all.size() == 30000 && q.empty());
    for (int i=0; i<30000; ++i) CHECK(all[i] == i);
}

int main()
{
    int failed = 0;
    auto run = [&](const char* name, auto test) {
        auto start = Clock::now();
        try {
            test();
            std::cout << "[PASS] " << name << " "
                      << std::chrono::duration<double, std::milli>(Clock::now()-start).count()
                      << " ms\n";
        } catch (const std::exception& e) {
            ++failed;
            std::cerr << "[FAIL] " << name << " " << e.what() << '\n';
        }
    };
    run("Q01 init", [] {
        expectThrow<std::invalid_argument>([]{ Queue invalid(0); });
        Queue q(2);
        CHECK(q.empty() && !q.full() && !q.isClosed() && q.capacity()==2);
    });
    run("Q02 FIFO", [] {
        Queue q(2);
        CHECK(q.push(1) && q.push(2) && q.full());
        CHECK(q.pop()==1 && q.pop()==2);
    });
    run("Q03 reject", [] {
        Queue q(1);
        CHECK(q.tryPush(1) && !q.tryPush(2) && q.pop()==1);
    });
    run("Q04 overwrite", [] {
        Queue q(2);
        q.push(1);
        q.push(2);
        CHECK(q.pushOverwrite(3) && q.size()==2);
        CHECK(q.pop()==2 && q.pop()==3);
    });
    run("Q05 empty", [] { Queue q(1); CHECK(!q.tryPop()); });
    run("Q06 block push", [] {
        Queue q(1);
        q.push(1);
        auto f = std::async(std::launch::async, [&]{ return q.push(2); });
        auto status = f.wait_for(30ms);
        CHECK(q.pop()==1);
        CHECK(f.get() && status==std::future_status::timeout && q.pop()==2);
    });
    run("Q07 block pop", [] {
        Queue q(1);
        auto f = std::async(std::launch::async, [&]{ return q.pop(); });
        auto status = f.wait_for(30ms);
        q.push(7);
        CHECK(f.get()==7 && status==std::future_status::timeout);
    });
    run("Q08 close", [] {
        Queue q(1);
        q.push(1);
        q.close();
        CHECK(!q.push(2) && !q.tryPush(2) && !q.pushOverwrite(2));
        CHECK(q.pop()==1 && !q.pop());
    });
    run("Q09 wakeup", [] {
        Queue full(1), empty(1);
        full.push(1);
        auto p = std::async(std::launch::async, [&]{ return full.push(2); });
        auto c = std::async(std::launch::async, [&]{ return empty.pop(); });
        auto ps = p.wait_for(30ms);
        auto cs = c.wait_for(30ms);
        full.close();
        empty.close();
        CHECK(!p.get() && !c.get());
        CHECK(ps==std::future_status::timeout && cs==std::future_status::timeout);
    });
    run("Q10 move", [] {
        BdQueue<std::unique_ptr<int>> q(1);
        q.push(std::make_unique<int>(1));
        auto value = std::make_unique<int>(2);
        CHECK(!q.tryPush(std::move(value)) && value);
        CHECK(q.pushOverwrite(std::move(value)) && !value);
        auto result = q.pop();
        CHECK(result && *result && **result==2);
    });
    run("Q11 concurrent", testQueueConcurrent);
    run("fresh task", testFreshTask);
    run("snapshot", testSnapshot);
    run("detection expansion", testDetectionExpansion);
    run("root failure", testRootFailure);
    run("construction", testConstruction);
    run("topology", testTopology);
    run("failure", testFailure);
    run("cancellation", testCancellation);
    run("expansion", testExpansion);
    run("concurrency", testConcurrency);
    return failed ? 1 : 0;
}
