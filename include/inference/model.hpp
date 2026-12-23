#pragma once

#include <opencv2/core/mat.hpp>

#include <map>
#include <string>

namespace vvision {

// 一个模型对应一份推理配置。算法负责图像预处理和结果解码。
class InferenceModel {
public:
    using OutputMap = std::map<std::string, cv::Mat>;

    virtual ~InferenceModel() = default;
    InferenceModel(const InferenceModel&) = delete;
    InferenceModel& operator=(const InferenceModel&) = delete;

    virtual cv::Size inputSize() const = 0;
    // 同步完成单次推理。输出按流名称索引，下一次推理不会覆盖已返回的数据。
    virtual OutputMap infer(const cv::Mat& input) = 0;

protected:
    InferenceModel() = default;
};

} // namespace vvision
