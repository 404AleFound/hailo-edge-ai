#pragma once
#include "frame.hpp"
#include "memory"

namespace hailo_edge_ai{

/*
==============================================================
模型数据类型定义
==============================================================
*/

// 输出类型基类
struct ResFrame {
    std::uint64_t fId = 0;
};

// 分类任务
struct ClsRes {
    float conf;
    std::uint32_t classId;
};

struct ClsFrame : public ResFrame {
    ClsRes res;
};

// 检测任务
struct Box {
    int lbx{}, lby{}, rtx{}, rty{};
    float conf;
    std::uint32_t classId;
};

using DetRes = std::vector<Box>;

struct DetFrame : public ResFrame{
    DetRes res;
};

/*
==============================================================
模型类定义
==============================================================
*/

// 统一的深度学习算法模型基类
template <typename Result>
class Model{
public:
    virtual ~Model() = default;
    virtual bool predict(const Frame&, Result&) = 0; 
};

// 目标检测算法
class Detector final : public Model<DetFrame>{
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
public:
    explicit Detector(const std::string& hef_path);
    ~Detector() override;
    bool predict(const Frame& frame, DetFrame& result) override;

};

// 图像分类算法
class Classifier final : public Model<ClsFrame>{
private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
public:
    Classifier();
    ~Classifier();
    bool predict(const Frame& frame, ClsFrame& result) override;
};
}
