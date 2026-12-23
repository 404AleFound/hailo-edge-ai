#pragma once

#include "inference/iinference_model.hpp"

#include <hailo/hailort.hpp>

#include <chrono>
#include <map>
#include <memory>
#include <string>

namespace vvision::detail {

// 一个模型独占一组绑定和缓冲区，仅由所属 Executor 的工作线程调用。
class HailoInfer final : public IInferenceModel {
public:
    HailoInfer(std::shared_ptr<hailort::VDevice> device, const std::string& path,
               std::chrono::milliseconds timeout);

    cv::Size inputSize() const override { return size_; }
    OutputMap infer(const cv::Mat& input) override;

private:
    std::shared_ptr<hailort::VDevice> device_;
    std::shared_ptr<hailort::InferModel> model_;
    const std::chrono::milliseconds timeout_;
    cv::Size size_;
    int type_;
    hailort::Buffer input_;
    std::map<std::string, hailort::Buffer> outputs_;
    hailort::ConfiguredInferModel configured_;
    hailort::ConfiguredInferModel::Bindings bindings_;
};

} // namespace vvision::detail
