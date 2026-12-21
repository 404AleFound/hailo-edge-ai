#pragma once

#include "core/ischeduler.hpp"

namespace vvision {

class FIFOScheduler final : public IScheduler {
public:
    using IScheduler::IScheduler;

private:
    void initialize(Context& ctx) override;
    std::vector<Task> transition(const Frame& frame, const Task& task, const Result& result) override;
};

} // namespace vvision
