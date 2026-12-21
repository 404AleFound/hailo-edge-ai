#pragma once

#include <opencv2/core/mat.hpp>
#include <chrono>
#include <cstdint>

namespace vvision {

using FrameId = std::uint64_t;                      // 帧编号
using VehicleId = std::uint32_t;                    // 一张图片中的车辆编号
using TrackId = std::uint64_t;                      // 车辆在连续帧中的追踪编号
using Clock = std::chrono::steady_clock;            // 负责存储当前时间
using TimePoint = Clock::time_point;                // 某一时刻的时间值

// 原始图像帧，采集缓冲区会被复用时需先复制图像
struct Frame {
    FrameId id{};                                       // 帧编号
    std::uint32_t source_id{};                          // 摄像头或视频源编号
    std::uint64_t sequence{};                           // 当前视频源内的帧序号
    cv::Mat image;                                      // 图像像素数据
    TimePoint capture_time{};                           // 采集时刻，用于计算端到端延迟
    std::int64_t pts_us{};                              // 视频播放时间戳，单位为微秒
    int width() const { return image.cols; }            // 获取图像帧的宽，单位像素
    int height() const { return image.rows; }           // 获取图像帧的高，单位像素
};

} // namespace vvision
