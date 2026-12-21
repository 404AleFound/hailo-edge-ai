#pragma once

#include "algorithm/ialgorithm.hpp"
#include "algorithm/iinference_backend.hpp"

namespace vvision {

class PlateDetector final : public IAlgorithm {
public:

    explicit PlateDetector(BackendPtr backend);

    bool initialize() override;

    AlgorithmResult execute(const Task&, Context&) override;

    TaskType taskType() const override { return TaskType::PlateDetection; }

    void shutdown() override;

private:

    BackendPtr backend_;
};

} // namespace vvision
