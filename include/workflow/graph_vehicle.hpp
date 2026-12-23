#pragma once

#include "framework/types.hpp"

namespace vvision {

// 为当前帧生成车辆检测、分类、车牌识别和追踪任务的回调。
TaskCallbacks makeVehicleCallbacks(const Frame&);

} // namespace vvision
