#include "jpeg.hpp"
#include <thread>

using namespace hailo_edge_ai;

int main() {
    JpegBuffer buffer;
    uint64_t sequence = 0;
    buffer.publish({1});
    auto first = buffer.wait(sequence);
    if (!first || *first != Bytes{1} || sequence != 1)
        return 1;

    buffer.publish({2});
    buffer.publish({3});
    auto latest = buffer.wait(sequence);
    if (!latest || *latest != Bytes{3} || *first != Bytes{1} || sequence != 3)
        return 2;

    std::thread producer([&] { buffer.publish({4}); });
    auto next = buffer.wait(sequence);
    producer.join();
    if (!next || *next != Bytes{4} || buffer.wait(sequence))
        return 3;
    return 0;
}
