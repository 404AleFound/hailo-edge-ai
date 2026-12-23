#pragma once

#include "framework/bqueue.hpp"
#include "framework/context.hpp"

#include <memory>

namespace vvision {

// 单个输出线程按 Context 登记顺序消费。
class ISink {
public:
    using ContextQueue = BQueue<std::shared_ptr<Context>>;

    explicit ISink(ContextQueue& queue);
    virtual ~ISink() = default;
    ISink(const ISink&) = delete;
    ISink& operator=(const ISink&) = delete;

    void run();

private:
    // 返回前释放状态锁，终态结果须保持稳定。
    virtual void waitFinished(Context& context) = 0;
    // 业务层决定如何输出或跳过失败帧。两个钩子均须在内部处理业务错误。
    virtual void consume(const Context& context) = 0;

    ContextQueue& queue_;
};

} // namespace vvision
