#pragma once

#include "algorithm/algorithm.hpp"

#include <memory>

namespace vvision {

class VehicleTracker final : public Algorithm {
public:
    VehicleTracker();

    TaskType taskType() const override { return TaskType::VehicleTracking; }

private:
    TaskOutput run(const Frame& frame, const TaskParams& params) override;

    struct State;
    std::shared_ptr<State> state_;
};

} // namespace vvision
