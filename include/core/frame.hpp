#pragma once

#include "frame.hpp"
#include "results.hpp"
#include "task.hpp"
#include "types.hpp"

#include <opencv2/core/mat.hpp>
#include <memory>
#include <atomic>
#include <stdexcept>
#include <utility>

namespace vvision {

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

using FramePtr = std::shared_ptr<const Frame>;          // 多个任务共享的只读帧指针

// 单帧的任务图、车辆结果和处理状态
struct FrameContext {

    // 创建上下文时必须传入有效的图像帧
    explicit FrameContext(FramePtr input) : frame(std::move(input)) 
    {
        if (!frame) throw std::invalid_argument("Missing frame");
    }

    const FramePtr frame;                               // 当前帧的原始数据
    
    TaskGraph task_graph;                               // 当前帧的任务及依赖关系
    
    mutable std::mutex result_mutex;                    // 保护多个任务对车辆结果的并发读写

    std::unordered_map<VehicleId, Vehicle> vehicles;    // 按帧内车辆编号保存各算法的结果
    
    TimePoint enqueue_time{};                           // 帧进入队列的时刻

    std::optional<TimePoint> start_time;                // 开始的处理时刻，尚未发生时为空

    std::optional<TimePoint> finish_time;               // 结束的处理时刻

    std::atomic<bool> cancelled{false};                 // 供多个线程检查的取消标志
};

using FrameContextPtr = std::shared_ptr<FrameContext>;  // 工作项持有该指针时，帧上下文保持有效

// 就绪队列中的工作项，调度属性从任务图中读取
struct WorkItem {
    
    FrameContextPtr context;                            // 任务所属的帧上下文

    TaskId task_id;                                     // 用于在任务图中查找待执行任务的编号

    TimePoint ready_time;                               // 任务进入就绪队列的时刻，用于统计排队耗时
};
} // namespace vvision
