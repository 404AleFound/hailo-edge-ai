#pragma once

#include "core/frame.hpp"

#include <opencv2/core/types.hpp>
#include <stdint.h>
#include <string>
#include <variant>
#include <vector>
#include <optional>

namespace vvision {

// ================================================
// 空占位算法
// ================================================

// 算法参数
struct EpParams {
    const bool param{false};
};

// 算法结果
struct EpOutput {
    const bool result{false};
};

// ================================================
// 模拟冒烟算法
// ================================================

// 算法参数
struct MkParams {
    uint64_t seed{1749};
    uint64_t min_delay_ms{500};
    uint64_t max_delay_ms{2000};
    float f_rate{0.1};
};

// 算法结果
struct MkOutput {
    bool Success;
};

// ================================================
// 车牌检测算法
// ================================================

// 算法参数
struct PdParams {
    uint64_t v_id{};
    cv::Rect2f v_roi;
};

// 算法结果
struct PdOutput {
    cv::Rect2f p_roi;
    float conf;
};

// ================================================
// 车牌识别算法
// ================================================

// 算法参数
struct PoParams {
    uint64_t v_id{};
    cv::Rect2f p_roi;
};

// 算法结果
struct PoOutput {
    std::string plt_num;
    float conf;
};

// ================================================
// 车辆属性分类算法
// ================================================

// 车辆属性分类算法参数
struct VcParams {
    uint64_t v_id{};
    cv::Rect2f v_roi{};
};

// 算法结果
struct VcOutput {
    std::vector<uint64_t> clss;
    std::vector<float> confs;
};

// ================================================
// 车辆检测算法
// ================================================

// 算法参数
struct VdParams {
    std::optional<cv::Rect2f> roi;
};

// 算法结果
struct VdOutput {
    std::vector<uint64_t> clss;
    std::vector<cv::Rect2f> rois;
    std::vector<float> confs;
};

// ================================================
// 车辆追踪算法
// ================================================

// 追踪输入中的单个车辆目标
struct VtTarget {
    uint64_t v_id{};                            // 帧内车辆编号
    cv::Rect2f bbox;                            // 车辆检测框
    float confidence{};                         // 检测置信度
    int class_id{-1};                           // 车辆类别
};

// 每帧更新一次追踪器；没有车辆时传入空列表。
struct VtParams {
    std::vector<VtTarget> targets;
};

// 当前帧中已关联到轨迹的车辆。v_id 沿用输入编号，不是 tracks 的下标。
struct VtTrack {
    uint64_t v_id{};                            // 帧内车辆编号，与 VtTarget 对应
    TrackId track_id{};                         // 同一视频源内的跨帧轨迹编号
    cv::Rect2f bbox;                            // 追踪器估计框，使用原图坐标
};

// 仅返回本帧已关联的目标，不包含纯预测轨迹。空列表表示成功但无匹配。
struct VtOutput {
    std::vector<VtTrack> tracks;
};

using TaskParams = std::variant<
    EpParams,
    MkParams,
    PdParams,
    PoParams,
    VcParams,
    VdParams,
    VtParams
>;

using TaskOutput = std::variant<
    EpOutput,
    MkOutput,
    PdOutput,
    PoOutput,
    VcOutput,
    VdOutput,
    VtOutput
>;
}