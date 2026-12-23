#pragma once

#include "algorithm/algorithm.hpp"
#include "inference/model.hpp"

#include <memory>

namespace vvision {

class VehicleClassifier final : public Algorithm {
public:
    explicit VehicleClassifier(std::unique_ptr<InferenceModel> model);

    TaskType taskType() const override { return TaskType::VehicleClassification; }

private:
    TaskOutput run(const Frame& frame, const TaskParams& params) override;

    std::unique_ptr<InferenceModel> model_;
};

} // namespace vvision
