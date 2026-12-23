#include "inference/hailo_backend.hpp"
#include "hailo_model.hpp"

#include <stdexcept>

namespace vvision {

HailoBackend::HailoBackend(std::chrono::milliseconds timeout) : timeout_(timeout)
{
    if (timeout_ <= std::chrono::milliseconds::zero())
        throw std::invalid_argument("Invalid Hailo inference timeout");

    device_ = hailort::VDevice::create_shared().expect("Cannot create Hailo VDevice");
}

InferenceBackend::ModelPtr
HailoBackend::loadModel(const std::string& path)
{
    return std::make_unique<detail::HailoModel>(device_, path, timeout_);
}

} // namespace vvision
