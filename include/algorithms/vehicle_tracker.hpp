#pragma once

#include "algorithm.hpp"

namespace vvision {

class VehicleTracker final : public IAlgorithm {
public:

    VehicleTracker();

    bool initialize() override;

    AlgorithmResult execute(const Task&, FrameContext&) override;

    TaskType taskType() const override { return TaskType::VehicleTracking; }

    void shutdown() override;

private:

    struct State;

    std::shared_ptr<State> state_;
};

} // namespace hailo_edge_ai::vision_v2
