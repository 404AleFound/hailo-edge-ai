#pragma once

#include <condition_variable>
#include <cstddef>
#include <deque>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <utility>

namespace vvision {

template<typename T>
class BQueue {
public:
    // capacity 必须大于 0；否则抛出 std::invalid_argument
    explicit BQueue(std::size_t capacity) : capacity_(capacity)
    {
        if (capacity == 0)
            throw std::invalid_argument("BQueue capacity must be positive");
    }

    BQueue(const BQueue&) = delete;
    BQueue& operator=(const BQueue&) = delete;

    // 入队成功返回 true；满或关闭时返回 false，不移动 value
    bool tryPush(T&& value)
    {
        return push(std::move(value), false);
    }

    // 队列满时阻塞等待；关闭时返回 false，不移动 value
    bool waitPush(T&& value)
    {
        return push(std::move(value), true);
    }

    // 立即尝试取出；队列为空时返回空值
    std::optional<T> tryPop() 
    { 
        return pop(false); 
    }

    // 等待数据；队列关闭且取空时返回空值
    std::optional<T> waitPop() 
    { 
        return pop(true); 
    }

    // 禁止继续入队并唤醒等待者；队列中已有元素仍可取出
    void close()
    {
        {
            std::lock_guard lock(mutex_);
            closed_ = true;
        }
        not_empty_.notify_all();
        not_full_.notify_all();
    }

    // 当前元素数是查询瞬间的快照
    std::size_t size() const
    {
        std::lock_guard lock(mutex_);
        return queue_.size();
    }

    // 查询当前队列的容量 
    std::size_t capacity() const noexcept 
    { 
        return capacity_; 
    }

private:
    bool push(T&& value, bool wait)
    {
        std::unique_lock lock(mutex_);
        if (wait) {
            not_full_.wait(lock, [this] {
                return closed_ || queue_.size() < capacity_;
            });
        }
        if (closed_ || queue_.size() == capacity_)
            return false;

        try {
            queue_.push_back(std::move(value));
        } catch (...) {
            not_full_.notify_one();
            throw;
        }
        lock.unlock();
        not_empty_.notify_one();
        return true;
    }

    std::optional<T> pop(bool wait)
    {
        std::unique_lock lock(mutex_);
        if (wait)
            not_empty_.wait(lock, [this] { return closed_ || !queue_.empty(); });
        if (queue_.empty())
            return std::nullopt;

        std::optional<T> value(std::in_place, std::move(queue_.front()));
        queue_.pop_front();
        lock.unlock();
        not_full_.notify_one();
        return value;
    }

    const std::size_t capacity_;
    std::deque<T> queue_;

    mutable std::mutex mutex_;
    std::condition_variable not_empty_;
    std::condition_variable not_full_;
    bool closed_{false};
};

} // namespace vvision
