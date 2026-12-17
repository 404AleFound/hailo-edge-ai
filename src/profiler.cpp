#include "profiler/profiler.hpp"
#include <stdexcept>
#include <type_traits>
#include <variant>

namespace vvision {

using Event = std::variant<TaskMetrics, FrameMetrics, SystemMetrics>;
static_assert(std::atomic<std::size_t>::is_always_lock_free);
static_assert(std::is_trivially_copyable_v<Event>);

// 单区同一时刻只允许一个写者。写者遇到竞争立即尝试下一区。
struct alignas(64) Profiler::Lane {
    std::atomic_flag busy = ATOMIC_FLAG_INIT;
    std::atomic<std::size_t> head{0}, tail{0};
    std::unique_ptr<Event[]> events;
};

Profiler::Profiler(std::size_t slots, std::size_t lanes)
    : capacity_(slots + 1), lane_count_(lanes)
{
    // 额外保留一个槽位区分空和满。
    if (!slots || !capacity_ || !lanes)
        throw std::invalid_argument("Invalid profiler capacity");
    lanes_ = std::make_unique<Lane[]>(lanes);
    for (std::size_t i = 0; i < lanes; ++i)
        lanes_[i].events = std::make_unique<Event[]>(capacity_);
}

Profiler::~Profiler() = default;

template<class T>
bool Profiler::record(const T& metrics) noexcept
{
    // 每个线程优先访问固定分区，无需维护线程注册表。
    static std::atomic<std::size_t> next_lane{0};
    thread_local const auto preferred = next_lane.fetch_add(1, std::memory_order_relaxed);
    auto index = preferred % lane_count_;
    for (std::size_t i = 0; i < lane_count_; ++i) {
        auto& lane = lanes_[index];
        if (++index == lane_count_) index = 0;
        if (lane.busy.test_and_set(std::memory_order_acquire)) continue;

        const auto tail = lane.tail.load(std::memory_order_relaxed);
        const auto next = (tail + 1) % capacity_;
        const bool available = next != lane.head.load(std::memory_order_acquire);
        if (available) {
            lane.events[tail] = metrics;
            // 数据写完后才发布，读者不会看到半条记录。
            lane.tail.store(next, std::memory_order_release);
        }
        lane.busy.clear(std::memory_order_release);
        if (available) return true;
    }
    dropped_.fetch_add(1, std::memory_order_relaxed);
    return false;
}

bool Profiler::recordTask(const TaskMetrics& m) noexcept { return record(m); }
bool Profiler::recordFrame(const FrameMetrics& m) noexcept { return record(m); }
bool Profiler::recordSystem(const SystemMetrics& m) noexcept { return record(m); }

std::size_t Profiler::droppedCount() const noexcept
{
    return dropped_.load(std::memory_order_relaxed);
}

MetricsSnapshot Profiler::read(bool consume) const
{
    // 只有读者之间互斥，写者不获取此锁。
    std::lock_guard<std::mutex> lock(reader_mutex_);
    MetricsSnapshot batch;
    std::vector<std::size_t> ends(lane_count_);
    for (std::size_t i = 0; i < lane_count_; ++i) {
        auto& lane = lanes_[i];
        ends[i] = lane.tail.load(std::memory_order_acquire);
        auto pos = lane.head.load(std::memory_order_relaxed);
        while (pos != ends[i]) {
            const auto& event = lane.events[pos];
            if (auto task = std::get_if<TaskMetrics>(&event))
                batch.tasks.push_back(*task);
            else if (auto frame = std::get_if<FrameMetrics>(&event))
                batch.frames.push_back(*frame);
            else
                batch.systems.push_back(std::get<SystemMetrics>(event));
            pos = (pos + 1) % capacity_;
        }
    }
    // 整批复制成功后才允许写者复用槽位。
    if (consume)
        for (std::size_t i = 0; i < lane_count_; ++i)
            lanes_[i].head.store(ends[i], std::memory_order_release);
    return batch;
}

MetricsSnapshot Profiler::snapshot() const { return read(false); }
MetricsSnapshot Profiler::drain() { return read(true); }

void Profiler::reset()
{
    std::lock_guard<std::mutex> lock(reader_mutex_);
    for (std::size_t i = 0; i < lane_count_; ++i) {
        auto& lane = lanes_[i];
        lane.head.store(lane.tail.load(std::memory_order_acquire), std::memory_order_release);
    }
}

} // namespace vvision
