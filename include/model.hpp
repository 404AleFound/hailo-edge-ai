#pragma once
#include "frame.hpp"
#include "memory"

namespace hailo_edge_ai{

/*
==============================================================
模型输入输出类型定义
==============================================================
*/

// 输出类型基类
struct ResFrame {
    virtual ~ResFrame() = default;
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

template <typename Result>
class Model{
public:
    virtual ~Model() = default;
    virtual bool predict(const Frame&, const Result*) = 0; 
};

class Detector final : public Model<DetFrame>{
private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
public:
    Detector();
    ~Detector();
    bool predict(const Frame&, const DetFrame*) override;

};

class Classifier final : public Model<ClsFrame>{
private:
    struct Impl;
    std::unique_ptr<Impl> m_impl;
public:
    Classifier();
    ~Classifier();
    bool predict(const Frame&, const ClsFrame*) override;
};
}
