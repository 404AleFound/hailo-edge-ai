#pragma once

#include "../core/frame.hpp"

namespace vvision {

struct AlgorithmResult {
    bool success{};

    std::string error_message;

    double preprocess_ms{};

    double inference_ms{};
    
    double postprocess_ms{};
};

class IAlgorithm {
public:

    virtual ~IAlgorithm() = default;

    virtual bool initialize() = 0;

    virtual AlgorithmResult execute(const Task&, FrameContext&) = 0;

    virtual TaskType taskType() const = 0;

    virtual void shutdown() = 0;
};

using AlgorithmPtr = std::shared_ptr<IAlgorithm>;

} // namespace vision_v2
