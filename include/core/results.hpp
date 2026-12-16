#pragma once

#include "types.hpp"

#include <opencv2/core/types.hpp>
#include <optional>
#include <string>

namespace vvision {

// 目标检测结果，边界框统一使用原图坐标
struct DetectionResult {

    cv::Rect2f bbox;                                // 汽车边界框左上角坐标及宽高

    int class_id = -1;                              // 目标类别编号，-1 表示未分类

    float confidence{};                             // 目标检测置信度
};

// 车牌位置和文字识别结果
struct PlateResult {

    cv::Rect2f bbox;                                // 车牌边界框左上角坐标及宽高
    
    float detection_confidence{};                   // 车牌检测置信度

    std::optional<std::string> text;                // 识别出的车牌文字，尚无结果时为空

    float confidence{};                             // 车牌文字识别置信度
};

// 需要识别的车辆信息
struct VehicleAttributes {
    
    std::string color;                              // 车辆颜色
    
    std::string type;                               // 车辆类型

    std::string brand;                              // 车辆品牌
    
    float color_confidence{};                       // 颜色分类置信度

    float type_confidence{};                        // 类型分类置信度

    float brand_confidence{};                       // 品牌分类置信度
};

// 最终汇总的车辆检测识别结果
struct Vehicle {

    VehicleId vehicle_id{};                         // 当前帧内的车辆编号
    
    DetectionResult detection;                      // 车辆检测框、类别及置信度
    
    std::optional<TrackId> track_id;                // 同一车辆在连续帧中的追踪编号
    
    std::optional<PlateResult> plate;               // 车牌检测和识别结果

    std::optional<VehicleAttributes> attributes;    // 车辆属性分类结果

};

} // namespace vvision
