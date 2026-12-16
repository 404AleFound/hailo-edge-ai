#pragma once

#include "../core/types.hpp"

#include <string>
#include <optional>
#include <functional>
#include <memory>

namespace vvision {

enum class DataType { UINT8, INT8, UINT16, FLOAT16, FLOAT32 };

enum class TensorLayout { NHWC, NCHW, Flat, Unknown };

struct QuantizationInfo {

    float scale = 1;

    std::int32_t zero_point{};
};


struct TensorInfo {
    std::string name;

    std::vector<std::int64_t> shape;

    DataType dtype = DataType::UINT8;

    TensorLayout layout = TensorLayout::Unknown;

    std::optional<QuantizationInfo> quantization;
};


struct Tensor {

    TensorInfo info;

    std::vector<std::uint8_t> data;

    auto byteSize() const { return data.size(); }
};


using TensorList = std::vector<Tensor>;


struct ModelConfig {

    std::string model_name;

    std::string model_path;

    DeviceType device = DeviceType::NPU;

    std::size_t batch_size = 1;

    double mock_latency_ms = 10;
};


struct InferenceResult {

    bool success{};

    std::string error_message;

    TensorList outputs;

    double inference_time_ms{};
};


using InferenceCallback = std::function<void(InferenceResult)>;


class IInferenceBackend {
public:
    virtual ~IInferenceBackend() = default;

    virtual bool initialize(const ModelConfig&) = 0;

    virtual std::vector<TensorInfo> getInputInfo() const = 0;

    virtual std::vector<TensorInfo> getOutputInfo() const = 0;

    virtual DeviceType deviceType() const = 0;

    virtual InferenceResult infer(const TensorList&) = 0;

    virtual bool supportsAsync() const { return false; }

    // Accepted requests retain inputs and call back exactly once.

    virtual bool inferAsync(std::shared_ptr<const TensorList>, InferenceCallback) { return false; }

    virtual void waitAll() = 0;

    virtual void shutdown() = 0;
};


using BackendPtr = std::shared_ptr<IInferenceBackend>;

} // namespace hailo_edge_ai::vision_v2
