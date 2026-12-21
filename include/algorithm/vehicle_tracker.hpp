#pragma once

#include "algorithm/ialgorithm.hpp"

namespace vvision {

class VehicleTracker final : public IAlgorithm {
public:

    VehicleTracker();

    bool initialize() override;

    AlgorithmResult execute(const Task&, Context&) override;

    TaskType taskType() const override { return TaskType::VehicleTracking; }

    void shutdown() override;

private:

    struct State;

    std::shared_ptr<State> state_;
};

} // namespace vvision
