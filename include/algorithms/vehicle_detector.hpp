#pragma once

#include "algorithm.hpp"
#include "../backend/iinference_backend.hpp"

namespace vvision {

class VehicleDetector final : public IAlgorithm {
public:

    explicit VehicleDetector(BackendPtr backend);

    bool initialize() override;

    AlgorithmResult execute(const Task&, FrameContext&) override;

    TaskType taskType() const override { return TaskType::VehicleDetection; }

    void shutdown() override;

private:

    BackendPtr backend_;
};

} // namespace hailo_edge_ai::vision_v2
