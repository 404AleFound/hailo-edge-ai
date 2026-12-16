#pragma once

#include "../core/frame.hpp"

#include <cstddef>
#include <optional>

namespace vvision {

class IScheduler {
public:
    virtual ~IScheduler() = default;

    virtual void submit(WorkItem item) = 0;

    virtual std::optional<WorkItem> tryNext(DeviceType device) = 0;

    virtual void onTaskFinished(const WorkItem&, double execution_ms) = 0;

    virtual std::size_t pendingCount() const = 0;
    
    virtual void cancelFrame(FrameId id) = 0;
};

} // namespace vvision
