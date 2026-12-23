#pragma once

#include "algorithm/ialgorithm.hpp"

namespace vvision {

// 参数错误抛出 std::invalid_argument，模拟计算失败则返回 EpOutput。
Result mock(const MkParams& params);

class MockAlgorithm final : public IAlgorithm {
public:
    TaskType taskType() const override { return TaskType::Mock; }

private:
    TaskOutput run(const Frame&, const TaskParams& params) override;
};

} // namespace vvision
