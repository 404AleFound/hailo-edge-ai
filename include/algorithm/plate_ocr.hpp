#pragma once

#include "algorithm/ialgorithm.hpp"
#include "algorithm/iinference_backend.hpp"

namespace vvision {

class PlateOCR final : public IAlgorithm {
public:

    explicit PlateOCR(BackendPtr backend);

    bool initialize() override;

    AlgorithmResult execute(const Task&, Context&) override;

    TaskType taskType() const override { return TaskType::PlateOCR; }

    void shutdown() override;

private:

    BackendPtr backend_;
};

} // namespace vvision
