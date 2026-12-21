#pragma once

#include "algorithm/ialgorithm.hpp"
#include "algorithm/iinference_backend.hpp"

namespace vvision {

class VehicleClassifier final : public IAlgorithm {
public:

    explicit VehicleClassifier(BackendPtr backend);

    bool initialize() override;

    AlgorithmResult execute(const Task&, Context&) override;

    TaskType taskType() const override { return TaskType::VehicleClassification; }

    void shutdown() override;

private:

    BackendPtr backend_;
};

} // namespace vvision
