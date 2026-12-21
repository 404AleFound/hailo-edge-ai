#pragma once

#include "algorithm/ialgorithm.hpp"
#include "algorithm/iinference_backend.hpp"

namespace vvision {

class VehicleDetector final : public IAlgorithm {
public:

    explicit VehicleDetector(BackendPtr backend);

    bool initialize() override;

    AlgorithmResult execute(const Task&, Context&) override;

    TaskType taskType() const override { return TaskType::VehicleDetection; }

    void shutdown() override;

private:

    BackendPtr backend_;
};

} // namespace vvision
