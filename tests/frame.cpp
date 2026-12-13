#include "frame.hpp"

int main() {
    hailo_edge_ai::Frame first;
    hailo_edge_ai::Frame second;
    first.yuyv.front() = 123;
    return first.id != 0 || first.yuyv.size() != 640 * 480 * 2 ||
           second.yuyv.front() != 0;
}
