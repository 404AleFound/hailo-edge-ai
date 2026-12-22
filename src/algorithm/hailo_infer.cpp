#include "algorithm/hailo_infer.hpp"

#include <hailo/hailort.hpp>

#include <limits>
#include <stdexcept>
#include <utility>

namespace vvision {
namespace {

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

hailort::Buffer
allocateBuffer(std::size_t bytes)
{
    // 由 HailoRT 分配 DMA 缓冲区，确保输出末页也满足对齐要求。
    return hailort::Buffer::create(bytes, 0, hailort::BufferStorageParams::create_dma())
        .expect("Cannot allocate Hailo buffer");
}

HailoInfer::HailoInfer(std::shared_ptr<hailort::VDevice> device, const std::string& path,
                       std::chrono::milliseconds timeout)
    : device_(std::move(device)),
      model_(device_->create_infer_model(path).expect("Cannot load HEF " + path)),
      timeout_(timeout)
{
    model_->set_batch_size(1);
    auto input = model_->input().expect("Expected a single HEF input");
    const auto shape = input.shape();
    if (input.format().order != HAILO_FORMAT_ORDER_NHWC ||
        (shape.features != 1 && shape.features != 3))
        throw std::invalid_argument("Expected an NHWC grayscale or RGB input");

    input.set_format_type(HAILO_FORMAT_TYPE_UINT8);
    size_ = cv::Size(shape.width, shape.height);
    type_ = CV_8UC(shape.features);
    const auto bytes = static_cast<std::size_t>(shape.width) * shape.height * shape.features;
    if (bytes != input.get_frame_size())
        throw std::invalid_argument("Unexpected HEF input size");

    input_ = allocateBuffer(bytes);
    std::map<std::string, hailort::MemoryView> buffers{{input.name(), hailort::MemoryView(input_)}};
    for (const auto& name : model_->get_output_names()) {
        auto output = model_->output(name).expect("Cannot access output " + name);
        if (output.is_nms() && output.format().order != HAILO_FORMAT_ORDER_HAILO_NMS_BY_CLASS)
            throw std::invalid_argument("Only NMS by class is supported for NMS outputs");

        output.set_format_type(HAILO_FORMAT_TYPE_FLOAT32);
        const auto size = output.get_frame_size();
        if (!size || size % sizeof(float) || size / sizeof(float) > std::numeric_limits<int>::max())
            throw std::invalid_argument("Invalid FLOAT32 output size for " + name);

        auto it = outputs_.emplace(name, allocateBuffer(size)).first;
        buffers.emplace(name, hailort::MemoryView(it->second));
    }
    configured_ = model_->configure().expect("Cannot configure HEF " + path);
    bindings_ = configured_.create_bindings(buffers).expect("Cannot bind HEF buffers");
}

IInferenceModel::OutputMap
HailoInfer::infer(const cv::Mat& input)
{
    if (input.size() != size_ || input.type() != type_)
        throw std::invalid_argument("Input image does not match HEF size or type");

    // copyTo 同时支持从大图裁剪出的非连续 ROI。
    cv::Mat image(size_, type_, input_.data());
    input.copyTo(image);
    const auto status = configured_.run(bindings_, timeout_);
    if (status != HAILO_SUCCESS)
        throw std::runtime_error("Hailo inference failed, status=" + std::to_string(status));

    OutputMap result;
    for (auto& [name, buffer] : outputs_) {
        const auto count = static_cast<int>(buffer.size() / sizeof(float));
        result.emplace(name, cv::Mat(1, count, CV_32F, buffer.data()).clone());
    }
    return result;
}

} // namespace

HailoBackend::HailoBackend(std::chrono::milliseconds timeout) : timeout_(timeout)
{
    if (timeout_ <= std::chrono::milliseconds::zero())
        throw std::invalid_argument("Invalid Hailo inference timeout");

    device_ = hailort::VDevice::create_shared().expect("Cannot create Hailo VDevice");
}

IInferenceBackend::ModelPtr
HailoBackend::loadModel(const std::string& path)
{
    return std::make_unique<HailoInfer>(device_, path, timeout_);
}

} // namespace vvision
