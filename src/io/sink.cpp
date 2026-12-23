#include "io/sink.hpp"

namespace vvision {

Sink::Sink(ContextQueue& queue) : queue_(queue) {}

void Sink::run()
{
    // 出队即释放队列槽位，局部强引用保持到本次输出结束。
    while (auto context = queue_.waitPop()) {
        if (!*context)
            continue;
        waitFinished(**context);
        consume(**context);
    }
}

} // namespace vvision
