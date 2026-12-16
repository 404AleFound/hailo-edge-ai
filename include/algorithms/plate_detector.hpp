#pragma once

#include "algorithm.hpp"
#include "../backend/iinference_backend.hpp"

namespace vvision {

class PlateDetector final : public IAlgorithm {
public:

    explicit PlateDetector(BackendPtr backend);

    bool initialize() override;

    AlgorithmResult execute(const Task&, FrameContext&) override;

    TaskType taskType() const override { return TaskType::PlateDetection; }

    void shutdown() override;

private:

    BackendPtr backend_;
};

} // namespace hailo_edge_ai::vision_v2
