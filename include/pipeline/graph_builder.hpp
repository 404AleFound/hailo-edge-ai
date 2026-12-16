#pragma once
#include "../core/frame.hpp"

namespace vvision {

// 每帧独立编号。初始只创建检测节点，检测完成后按车辆数量扩图。
class GraphBuilder {
public:
    void buildInitial(FrameContext& context) const;
    void expandAfterDetection(FrameContext& context) const;
};

} // namespace vvision
