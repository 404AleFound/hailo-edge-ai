#pragma once
#include <cstddef>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <utility>

namespace hailo_edge_ai {


template <class T>
class BoundedQueue {
public:
    BoundedQueue(std::size_t capacity) : capacity_(capacity)
    {   
        blocking_ = false;
        if (capacity_ == 0)
            throw std::invalid_argument("BoundedQueue: capacity must lager than 0.");
    }

    BoundedQueue(std::size_t capacity, bool blocking) : capacity_(capacity), blocking_(blocking)
    {
        if (capacity_ == 0)
            throw std::invalid_argument("BoundedQueue: capacity must lager than 0.");
    }
public:
    bool 
    push(T value)
    {
        std::unique_lock<std::mutex> lock(mutex_);

        if (blocking_) {
            not_full_.wait(lock, [this] {
                return closed_ || items_.size() < capacity_;
            });
        }

        if (closed_) return false;

        items_.push_back(std::move(value));
        if (items_.size() > capacity_) {
            items_.pop_front();
        }

        not_empty_.notify_one();
        return true;
    }

    std::optional<T> 
    pop()
    {
        std::unique_lock<std::mutex> lock(mutex_);

        not_empty_.wait(lock, [this] {
            return closed_ || !items_.empty();
        });

        if (items_.empty()) {
            return std::nullopt;
        }

        T value = std::move(items_.front());
        items_.pop_front();

        lock.unlock();
        not_full_.notify_one();
        return value;
    }

    void 
    close()
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            closed_ = true;
        }

        not_empty_.notify_all();
        not_full_.notify_all();
    }

private:
    const std::size_t capacity_;
    bool blocking_;
    std::deque<T> items_;
    std::mutex mutex_;
    std::condition_variable not_empty_;
    std::condition_variable not_full_;
    bool closed_ = false;
};
}