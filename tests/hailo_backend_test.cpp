#include "algorithm/hailo_infer.hpp"

#include <opencv2/core.hpp>

#include <iostream>
#include <stdexcept>

using namespace vvision;

int main(int argc, char** argv)
try {
    if (argc != 2)
        throw std::invalid_argument("Expected a single RGB HEF path");

    // 使用同一份 HEF 创建两个独立模型，只打开一台 VDevice。
    HailoBackend backend;
    auto first = backend.loadModel(argv[1]);
    auto second = backend.loadModel(argv[1]);
    const auto size = first->inputSize();
    if (size.empty() || size != second->inputSize() || first.get() == second.get())
        throw std::logic_error("Invalid Hailo model instances");

    cv::Mat frame(size.height + 2, size.width + 2, CV_8UC3, cv::Scalar::all(0));
    const cv::Mat roi = frame(cv::Rect(1, 1, size.width, size.height));
    try {
        first->infer(cv::Mat{});
        throw std::logic_error("Accepted empty input");
    } catch (const std::invalid_argument&) {}

    auto original = first->infer(roi);
    if (original.empty())
        throw std::logic_error("Missing Hailo outputs");

    // 保留第一份输出，交替执行两个模型，检查下一次推理不会覆盖旧数据。
    IInferenceModel::OutputMap saved;
    for (const auto& [name, out] : original)
        saved.emplace(name, out.clone());

    frame.setTo(cv::Scalar::all(128));
    auto other = second->infer(roi);
    auto again = first->infer(roi);
    for (const auto& [name, out] : original) {
        if (out.type() != CV_32F || out.empty() || out.data == again.at(name).data ||
            out.data == other.at(name).data || cv::norm(saved.at(name), out, cv::NORM_INF) != 0)
            throw std::logic_error("Invalid or overwritten Hailo output");
        std::cout << name << " input=" << size << " bytes=" << out.total() * out.elemSize() << '\n';
    }
} catch (const std::exception& error) {
    std::cerr << error.what() << '\n';
    return 1;
}
