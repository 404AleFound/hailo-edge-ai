#pragma once

#include "algorithm/ialgorithm.hpp"
#include "inference/iinference_model.hpp"

#include <memory>

namespace vvision {

class VehicleDetector final : public IAlgorithm {
public:
    explicit VehicleDetector(std::unique_ptr<IInferenceModel> model);

    TaskType taskType() const override { return TaskType::VehicleDetection; }

private:
    TaskOutput run(const Frame& frame, const TaskParams& params) override;

    std::unique_ptr<IInferenceModel> model_;
};

} // namespace vvision
