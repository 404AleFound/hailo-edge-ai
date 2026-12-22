#pragma once

#include "core/frame.hpp"
#include "core/task.hpp"

namespace vvision {

class IAlgorithm {
public:
    virtual ~IAlgorithm() = default;
    IAlgorithm(const IAlgorithm&) = delete;
    IAlgorithm& operator=(const IAlgorithm&) = delete;

    // 算法支持的任务类型
    virtual TaskType taskType() const = 0;

    // 由 Executor 调用，校验任务类型并封装结果。异常交给 Executor 处理。
    Result execute(const Frame& frame, const Task& task);

protected:
    IAlgorithm() = default;

private:
    // 使用标准算法输入和输出，允许追踪等算法维护跨帧状态
    virtual TaskOutput run(const Frame& frame, const TaskParams& params) = 0;
};

} // namespace vvision
