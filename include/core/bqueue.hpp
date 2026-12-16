#pragma once

#include <condition_variable>
#include <cstddef>
#include <deque>
#include <mutex>
#include <optional>
#include <stdexcept>
#include <utility>

namespace vvision {

template<class T>
class BdQueue {
public:
    explicit BdQueue(std::size_t capacity) : capacity_(capacity)
    {
        if (!capacity_) throw std::invalid_argument("Queue capacity must be positive");
    }
public:
/**
 * ======================================================================
 * 对外封装的容器接口
 * ======================================================================
*/

    // 阻塞写入，等待空位或队列关闭
    bool push(const T& value) { 
        return waitInsert(value); 
    }
    bool push(T&& value) { 
        return waitInsert(std::move(value)); 
    }

    // 非阻塞写入，不等待空位，满或关闭时返回 false，保留传入的元素
    bool tryPush(const T& value) { 
        return tryInsert(value); 
    }
    bool tryPush(T&& value) { 
        return tryInsert(std::move(value)); 
    }

    // 非阻塞写入，满时丢弃最旧元素，适用于实时视频帧
    bool pushOverwrite(const T& value) { 
        return overwrite(value); 
    }
    bool pushOverwrite(T&& value) { 
        return overwrite(std::move(value)); 
    }

    // 阻塞出队，关闭且取空后返回空值
    std::optional<T> pop() { 
        return take(true); 
    }

    // 非阻塞出队，队列为空时立即返回空值
    std::optional<T> tryPop() { 
        return take(false); 
    }

    // 唤醒所有等待线程，允许消费者取完剩余元素
    void 
    close() {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            closed_ = true;
        }
        not_empty_.notify_all();
        not_full_.notify_all();
    }

public:
/**
 * ======================================================================
 * 状态查询函数
 * ======================================================================
*/  
    // 查询队列元素个数
    std::size_t size() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return items_.size();
    }

    // 查询队列容量
    std::size_t capacity() const
    { 
        return capacity_; 
    }

    // 查询队列是否空
    bool empty() const { 
        return size() == 0; 
    }

    // 查询队列是否满
    bool full() const { 
        return size() == capacity_; 
    }

    // 查询队列是否关闭
    bool 
    isClosed() const {
        std::lock_guard<std::mutex> lock(mutex_);
        return closed_;
    }

private:
/**
 * ======================================================================
 * 实际操作容器的函数
 * ======================================================================
*/
    // 阻塞插入
    template<class U>
    bool waitInsert(U&& value)
    {
        std::unique_lock<std::mutex> lock(mutex_);

        not_full_.wait(lock, [this] {
            return closed_ || items_.size() < capacity_;
        });

        if (closed_) return false;

        return append(lock, std::forward<U>(value));
    }

    // 非阻塞插入，直接丢弃
    template<class U>
    bool tryInsert(U&& value)
    {
        std::unique_lock<std::mutex> lock(mutex_);

        if (closed_ || items_.size() >= capacity_) return false;

        return append(lock, std::forward<U>(value));
    }

    // 非阻塞插入，覆盖最旧元素
    template<class U>
    bool overwrite(U&& value)
    {
        std::unique_lock<std::mutex> lock(mutex_);

        if (closed_) return false;

        return append(lock, std::forward<U>(value));
    }

    // 调用方持锁。只有覆盖写入允许在满队列上追加，成功后再移除旧元素
    template<class U>
    bool append(std::unique_lock<std::mutex>& lock, U&& value)
    {
        items_.push_back(std::forward<U>(value));

        if (items_.size() > capacity_) items_.pop_front();

        lock.unlock();

        not_empty_.notify_one();

        return true;
    }

    // 调用方持有锁。
    std::optional<T> 
    take(bool wait) 
    {
        // 持有锁
        std::unique_lock<std::mutex> lock(mutex_);

        if (wait) {
            not_empty_.wait(lock, [this] { return closed_ || !items_.empty(); });
        }

        if (items_.empty()) return std::nullopt;

        T value = std::move(items_.front());

        items_.pop_front();

        // 释放锁
        lock.unlock();

        // 通知非满，可以插入
        not_full_.notify_one();

        return value;
    }

private:
/**
 * ======================================================================
 * 私有类成员
 * ======================================================================
*/

    const std::size_t capacity_;                        // 队列的容量

    std::deque<T> items_;                               // 实际存储元素的容器，双端队列

    mutable std::mutex mutex_;                          // 并发操作的互斥锁
    
    std::condition_variable not_empty_, not_full_;      // 并发操作的条件变量
    
    bool closed_ = false;                               // 是否关闭关键字
};

} // namespace vvision
