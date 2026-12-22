#pragma once

#include "core/ialgorithm.hpp"
#include "core/iinference_model.hpp"

#include <memory>

namespace vvision {

class PlateOCR final : public IAlgorithm {
public:
    explicit PlateOCR(std::unique_ptr<IInferenceModel> model);

    TaskType taskType() const override { return TaskType::PlateOcr; }

private:
    TaskOutput run(const Frame& frame, const TaskParams& params) override;

    std::unique_ptr<IInferenceModel> model_;
};

} // namespace vvision
