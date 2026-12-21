#include "core/isource.hpp"

#include <iostream>
#include <utility>

namespace vvision {

ISource::ISource(BQueue<Frame>& queue) : queue_(queue) {}

void ISource::run()
{
    while (!stopRequested()) {
        auto frame = read();
        if (!frame)
            break;
        if (!queue_.tryPush(std::move(*frame)))
            std::clog << "[Source] Data submission failed; dropping input\n";
    }
}

void ISource::requestStop() noexcept
{
    stop_.store(true);
}

bool ISource::stopRequested() const noexcept
{
    return stop_.load();
}

} // namespace vvision
