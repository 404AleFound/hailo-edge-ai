#pragma once

#include "frame.hpp"
#include <condition_variable>
#include <memory>
#include <mutex>

namespace hailo_edge_ai {

class JpegEncoder {
private:
    struct Impl;
    std::unique_ptr<Impl> p;

public:
    JpegEncoder();
    ~JpegEncoder();
    Bytes encode(const Frame& frame);
};

// Single producer and consumer. Slow readers skip intermediate images.
class JpegBuffer {
private:
    std::mutex mu;
    std::condition_variable cv;
    uint64_t seq = 0;
    std::shared_ptr<const Bytes> data;

public:
    void publish(Bytes jpeg);
    std::shared_ptr<const Bytes> wait(uint64_t& last);
};

} // namespace hailo_edge_ai
