#pragma once

#include "framework/types.hpp"
#include "inference/model.hpp"

#include <memory>
#include <string>

namespace vvision {

// 每个执行器独占一个推理后端，各算法独占从该后端加载的模型。
class InferenceBackend {
public:
    using ModelPtr = std::unique_ptr<InferenceModel>;

    virtual ~InferenceBackend() = default;
    InferenceBackend(const InferenceBackend&) = delete;
    InferenceBackend& operator=(const InferenceBackend&) = delete;

    virtual TaskDevice device() const noexcept = 0;
    virtual ModelPtr loadModel(const std::string& path) = 0;

protected:
    InferenceBackend() = default;
};

} // namespace vvision
