#pragma once

#include "frame.hpp"
#include <atomic>
#include <memory>
#include <string>

namespace hailo_edge_ai {

class VideoSource {
public:
    virtual ~VideoSource() = default;
    // False means EOF or cancellation. Unrecoverable errors throw.
    virtual bool read(Frame& frame) = 0;

protected:
    explicit VideoSource(const std::atomic_bool& stop) : stop(stop) {}
    const std::atomic_bool& stop;
};

class CameraSource final : public VideoSource {
public:
    CameraSource(const std::string& device, const std::atomic_bool& stop);
    ~CameraSource() override;
    bool read(Frame& frame) override;

private:
    struct Impl;
    std::string device;
    std::unique_ptr<Impl> p;
    void open();
    void capture(Frame& frame);
};

class FileSource final : public VideoSource {
public:
    FileSource(const std::string& path, const std::atomic_bool& stop);
    ~FileSource() override;
    bool read(Frame& frame) override;

private:
    struct Impl;
    std::unique_ptr<Impl> p;
};

class TestSource final : public VideoSource {
public:
    explicit TestSource(const std::atomic_bool& stop);
    bool read(Frame& frame) override;

private:
    Clock::time_point next;
};

} // namespace hailo_edge_ai
