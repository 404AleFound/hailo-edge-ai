#pragma once

#include "algorithm/ialgorithm.hpp"
#include "inference/iinference_model.hpp"

#include <memory>

namespace vvision {

class PlateDetector final : public IAlgorithm {
public:
    explicit PlateDetector(std::unique_ptr<IInferenceModel> model);

    TaskType taskType() const override { return TaskType::PlateDetection; }

private:
    TaskOutput run(const Frame& frame, const TaskParams& params) override;

    std::unique_ptr<IInferenceModel> model_;
};

} // namespace vvision
