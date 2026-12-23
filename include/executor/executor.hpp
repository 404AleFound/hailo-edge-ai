#pragma once

#include "algorithm/algorithm.hpp"
#include "common/bqueue.hpp"
#include "common/types.hpp"
#include "framework/scheduling.hpp"
#include "framework/task.hpp"
#include "inference/backend.hpp"

#include <functional>
#include <memory>
#include <optional>
#include <unordered_map>

namespace vvision {

// Executor 管理设备计算资源，从设备队列取出工作项并调用对应算法。
// Pipeline 管理执行线程，Scheduler 通过回调维护任务生命周期。
class Executor {
public:
    // 任务执行事件回调
    using StartCallback  = std::function<bool(const WorkItem&)>;
    using FinishCallback = std::function<void(const WorkItem&, Result)>;

    // 计算资源
    using AlgorithmPtr = std::unique_ptr<Algorithm>;
    using BackendPtr   = std::unique_ptr<InferenceBackend>;

    virtual ~Executor() = default;
    Executor(const Executor&) = delete;
    Executor(Executor&&) = delete;
    Executor& operator=(const Executor&) = delete;
    Executor& operator=(Executor&&) = delete;

    // 在 run() 启动前注册算法并移交所有权，同一 TaskType 只能注册一次。
    void        registerAlgorithm(AlgorithmPtr);

    // 执行器信息查询
    TaskDevice  device() const noexcept;
    bool        hasAlgorithm(TaskType) const;

    // 由 Pipeline 的工作线程调用，队列关闭并排空且所有在途任务结算后返回。
    void        run();

protected:
    Executor(TaskDevice,
             BQueue<WorkItem>&,
             StartCallback,
             FinishCallback,
             BackendPtr = nullptr);

    // 默认单线程同步执行，派生类可重写以支持线程池、异步推理或批量执行。
    virtual void runImpl();

    // 工作项获取
    std::optional<WorkItem> waitTask();    // 阻塞获取，队列关闭且排空时返回空值
    std::optional<WorkItem> tryTask();     // 非阻塞获取，队列为空时返回空值

    // 开始回调返回 false 时跳过任务。每个成功开始的任务必须且只能上报一次执行结果。
    bool onTaskStarted(const WorkItem&);
    void onTaskFinished(const WorkItem&, Result);

    // 算法查询与执行
    Algorithm& getAlgorithm(TaskType);    // 获取已注册的算法
    Result execute(const WorkItem&);      // 同步执行任务，异常封装为失败结果

private:
    // 执行设备及任务队列
    const TaskDevice                           device_;
    BQueue<WorkItem>&                          queue_;

    // 任务执行事件回调
    StartCallback                              on_start_;
    FinishCallback                             on_finish_;

    // 按声明的逆序析构，确保算法及模型先于推理后端释放。
    BackendPtr                                 backend_;
    std::unordered_map<TaskType, AlgorithmPtr> algorithms_;
};

} // namespace vvision
