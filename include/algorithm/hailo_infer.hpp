#pragma once

#include <hailo/hailort.hpp>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>
#include <iostream>
#include <opencv2/opencv.hpp>
#include <opencv2/highgui.hpp>
#include <opencv2/core/matx.hpp>
#include <opencv2/imgcodecs.hpp>


namespace vvision {

using InputMap = std::map<std::string, std::vector<cv::Mat>>;

/**
 * 对 HailoRT 异步推理流程进行封装。
 * 调用方传入按模型输入流组织的 cv::Mat 批次，推理完成后通过回调函数输出结果。
 */
class HailoInfer {

/**
 * ====================================================================================
 * 类构造、析构函数相关
 * ====================================================================================
 */
public:
    HailoInfer(const std::string &hef_path,
               size_t batch_size,
               hailo_format_type_t input_type = HAILO_FORMAT_TYPE_AUTO,
               hailo_format_type_t output_type = HAILO_FORMAT_TYPE_AUTO);
        
    HailoInfer(const std::string &hef_path, const std::string &group_id,
               size_t batch_size,
               hailo_format_type_t input_type = HAILO_FORMAT_TYPE_AUTO,
               hailo_format_type_t output_type = HAILO_FORMAT_TYPE_AUTO);
/**
 * ====================================================================================
 * 类公共方法接口
 * ====================================================================================
 */
public:
    const std::vector<hailort::InferModel::InferStream>& 
    get_inputs();

    const std::vector<hailort::InferModel::InferStream>& 
    get_outputs();

    const std::shared_ptr<hailort::InferModel> 
    get_infer_model();

    hailo_3d_image_shape_t 
    get_model_shape();

    size_t 
    get_output_vstream_infos_size();

    void
    infer(const InputMap &inputs, 
          std::function<void(const hailort::AsyncInferCompletionInfo &,
                             const std::vector<std::pair<uint8_t*, hailo_vstream_info_t>> &,
                             const std::vector<std::shared_ptr<uint8_t>> &)> callback);

    void
    run_async(const std::vector<std::pair<uint8_t*, hailo_vstream_info_t>> &output_data_and_infos,
              const std::vector<std::shared_ptr<uint8_t>> &output_guards,
              const std::vector<std::shared_ptr<cv::Mat>> &input_image_guards,
              std::function<void(const hailort::AsyncInferCompletionInfo &,
                                 const std::vector<std::pair<uint8_t*, hailo_vstream_info_t>> &,
                                 const std::vector<std::shared_ptr<uint8_t>> &)> callback);

    void 
    wait_for_last_job();
/**
 * ====================================================================================
 * 类私有成员
 * ====================================================================================
 */
private:
    // 指向 hailo 推理设备的私有指针
    std::unique_ptr<hailort::VDevice> vdevice;

    // 指向 hailo 推理模型的共享指针，从 HEF 文件加载得到
    std::shared_ptr<hailort::InferModel> infer_model;

    // 配置后的模型，供提交推理使用
    hailort::ConfiguredInferModel configured_infer_model;

    // 保持输入和输出缓冲区的绑定
    std::vector<hailort::ConfiguredInferModel::Bindings> multiple_bindings;

    // 保存最近一次提交的异步任务的句柄
    hailort::AsyncInferJob last_infer_job;

    // 按名称保存输出流的元数据
    std::map<std::string, hailo_vstream_info_t> output_vstream_info_by_name;

    // 一次可以推理的样本批次大小
    size_t batch_size;
/**
 * ====================================================================================
 * 类私有辅助函数
 * ====================================================================================
 */
private:
    /**
     * 
     */
    void 
    set_input_buffers(const InputMap& inputs, 
                      std::vector<std::shared_ptr<cv::Mat>>& image_guards);

    /**
     * 
     */
    std::vector<std::pair<uint8_t*, hailo_vstream_info_t>>
    prepare_output_buffers(std::vector<std::shared_ptr<uint8_t>> &output_guards);
};

} // namespace vvision
