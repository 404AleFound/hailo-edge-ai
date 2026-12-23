#pragma once

#include "algorithm/algorithm.hpp"
#include "inference/model.hpp"

#include <memory>

namespace vvision {

class PlateOcr final : public Algorithm {
public:
    explicit PlateOcr(std::unique_ptr<InferenceModel> model);

    TaskType taskType() const override { return TaskType::PlateOcr; }

private:
    TaskOutput run(const Frame& frame, const TaskParams& params) override;

    std::unique_ptr<InferenceModel> model_;
};

} // namespace vvision
