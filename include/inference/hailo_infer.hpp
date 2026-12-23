#pragma once

#include "inference/iinference_backend.hpp"

#include <chrono>
#include <memory>

namespace hailort {
class VDevice;
}

namespace vvision {

// 同一个 NPUExecutor 的所有 HEF 共用一台 VDevice。
// 支持单张 UINT8 NHWC 图像，输出按流名称保存为一维 FLOAT32 数据。
class HailoBackend final : public IInferenceBackend {
public:
    explicit HailoBackend(std::chrono::milliseconds timeout = std::chrono::seconds{10});

    TaskDevice device() const noexcept override { return TaskDevice::NPU; }
    ModelPtr loadModel(const std::string& path) override;

private:
    const std::chrono::milliseconds timeout_;
    std::shared_ptr<hailort::VDevice> device_;
};

} // namespace vvision
