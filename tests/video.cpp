#include "video.hpp"
#include "jpeg.hpp"
#include <stdexcept>

using namespace hailo_edge_ai;

int main() {
    std::atomic_bool stop{false};
    TestSource generated(stop);
    VideoSource& source = generated;
    Frame frame;
    if (!source.read(frame) || frame.id != 1 || frame.yuyv[1] != 128)
        return 1;
    const auto received = frame.received;
    if (!source.read(frame) || frame.id != 2 || frame.received <= received)
        return 2;

    JpegEncoder encoder;
    auto image = encoder.encode(frame);
    if (image.size() < 4 || image[0] != 0xff || image[1] != 0xd8 ||
        image[image.size() - 2] != 0xff || image.back() != 0xd9)
        return 3;

    stop = true;
    CameraSource camera("/dev/null", stop);
    if (source.read(frame) || camera.read(frame))
        return 4;
    try {
        FileSource file("/dev/null", stop);
        return 5;
    } catch (const std::runtime_error&) {
        return 0;
    }
}
