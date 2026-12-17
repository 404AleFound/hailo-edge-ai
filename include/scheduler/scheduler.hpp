#pragma once

#include "../core/frame.hpp"

#include <cstddef>
#include <optional>

namespace vvision {

// 调度器抽象接口，管理各设备的就绪任务
class IScheduler {
public:
    // 允许通过基类指针正确销毁派生类对象
    virtual ~IScheduler() = default;

    /**
     * ============================================================
     * 任务入队与获取
     * ============================================================
     */

    // 将一个就绪任务加入到对应设备的队列中
    virtual void submit(WorkItem item) = 0;

    // 非阻塞取任务，当前没有任务就返回空值
    virtual std::optional<WorkItem> tryNext(DeviceType device) = 0;

    // 阻塞取任务，队列为空时等待；队列关闭且取空后返回空值
    virtual std::optional<WorkItem> waitNext(DeviceType device) = 0;

    /**
     * ============================================================
     * 任务执行状态同步
     * ============================================================
     */

    // 每次 waitNext 成功领取任务后，处理结束时配对调用一次
    virtual void workerDone(DeviceType device) = 0;

    // 等待指定设备的队列为空，且已领取的任务已经处理完毕
    virtual void waitIdle(DeviceType device) = 0;

    /**
     * ============================================================
     * 队列管理
     * ============================================================
     */

    // 关闭指定设备的队列，唤醒等待中的线程，已入队任务仍可取出
    virtual void closeDevice(DeviceType device) = 0;

    // 关闭所有设备的队列
    virtual void shutdown() = 0;

    /**
     * ============================================================
     * 调度反馈
     * ============================================================
     */

    // 反馈任务执行耗时，单位为毫秒
    virtual void onTaskFinished(const WorkItem&, double execution_ms) = 0;

    // 队列状态查询与取消

    // 获取所有设备队列中等待领取的任务总数
    virtual std::size_t pendingCount() const = 0;
    
    // 移除指定帧的排队任务，已领取任务及任务图状态由上层处理
    virtual void cancelFrame(FrameId id) = 0;
};

} // namespace vvision
