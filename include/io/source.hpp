#pragma once

#include "framework/bqueue.hpp"
#include "framework/types.hpp"

#include <atomic>
#include <optional>

namespace vvision {

// Pipeline 持有输入队列，在采集线程退出后关闭队列。
class Source {
public:
    explicit Source(BQueue<Frame>& queue);
    virtual ~Source() = default;
    Source(const Source&) = delete;
    Source& operator=(const Source&) = delete;

    void run();
    void requestStop() noexcept;

protected:
    bool stopRequested() const noexcept;

private:
    // nullopt 表示采集结束。阻塞采集需使用超时并检查停止请求。
    virtual std::optional<Frame> read() = 0;

    BQueue<Frame>& queue_;
    std::atomic<bool> stop_{false};
};

} // namespace vvision
