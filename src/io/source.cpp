#include "io/source.hpp"

#include <iostream>
#include <utility>

namespace vvision {

Source::Source(BQueue<Frame>& queue) : queue_(queue) {}

void Source::run()
{
    while (!stopRequested()) {
        auto frame = read();
        if (!frame)
            break;
        if (!queue_.tryPush(std::move(*frame)))
            std::clog << "[Source] Data submission failed; dropping input\n";
    }
}

void Source::requestStop() noexcept
{
    stop_.store(true);
}

bool Source::stopRequested() const noexcept
{
    return stop_.load();
}

} // namespace vvision
