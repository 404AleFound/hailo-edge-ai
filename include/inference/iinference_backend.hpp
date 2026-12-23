#pragma once

#include "inference/iinference_model.hpp"
#include "framework/types.hpp"

#include <memory>
#include <string>

namespace vvision {

// 每个执行器独占一个推理后端，各算法独占从该后端加载的模型。
class IInferenceBackend {
public:
    using ModelPtr = std::unique_ptr<IInferenceModel>;

    virtual ~IInferenceBackend() = default;
    IInferenceBackend(const IInferenceBackend&) = delete;
    IInferenceBackend& operator=(const IInferenceBackend&) = delete;

    virtual TaskDevice device() const noexcept = 0;
    virtual ModelPtr loadModel(const std::string& path) = 0;

protected:
    IInferenceBackend() = default;
};

} // namespace vvision
