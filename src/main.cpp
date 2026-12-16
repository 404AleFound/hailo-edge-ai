#include "http.hpp"
#include "jpeg.hpp"
#include "logging.hpp"
#include "video.hpp"
#include "../include/core/bqueue.hpp"
#include "../include/frame.hpp"
#include "../include/model.hpp"

#include <csignal>
#include <cstdlib>
#include <thread>
#include <opencv2/opencv.hpp>
#include <opencv2/highgui.hpp>
#include <opencv2/core/matx.hpp>
#include <opencv2/imgcodecs.hpp>

namespace hailo_edge_ai {

static std::atomic_bool stop{false};
static_assert(std::atomic_bool::is_always_lock_free);
static void quit(int) {
    stop.store(true);
}

static std::unique_ptr<VideoSource> createVideoSource(const std::string& mode,
                                                      const std::string& input) {
    if (mode == "--file")
        return std::make_unique<FileSource>(input, stop);
    if (mode == "--test")
        return std::make_unique<TestSource>(stop);
    return std::make_unique<CameraSource>(input, stop);
}

static void produce(VideoSource& source, JpegBuffer& buffer) {
    JpegEncoder encoder;
    RawFrame frame;
    auto stats = Clock::now();
    int count = 0;
    int encoded = 0;
    while (!stop && source.read(frame)) {
        ++count;
        if (frame.id % 2 == 1) {
            buffer.publish(encoder.encode(frame));
            ++encoded;
        }

        const auto now = Clock::now();
        const double elapsed = std::chrono::duration<double>(now - stats).count();
        if (elapsed >= 5) {
            LOG_INFO << "input fps=" << count / elapsed << " JPEG fps=" << encoded / elapsed;
            stats = now;
            count = encoded = 0;
        }
    }
}

void
pipeline(VideoSource& source, const std::atomic_bool& stop)
{
    // 预处理器
    PreProcessor pre_processor;
    // 检测器
    Detector detector;
    // 跟踪器
    Tracker tracker;
    // 分类器
    Classifier classifier;
    // 渲染器
    PostProcessor renderer;
    // 编码器
    Encoder encoder;

    // 原始帧缓存队列
    vvision::BdQueue<RawFrame> queue_rf{30};

    // 预处理帧缓存队列
    vvision::BdQueue<FramePackt<cv::Mat>> queue_pr{30};

    // 渲染帧缓存队列



};

int main(int argc, char** argv) {
    std::signal(SIGPIPE, SIG_IGN);
    std::signal(SIGINT, quit);
    std::signal(SIGTERM, quit);
    auto& logger = logging::Logger::instance();
    if (const char* path = std::getenv("PI_STREAM_LOG_FILE")) {
        if (!logger.setFile(path)) {
            LOG_WARN << "Could not open log file: " << path;
        }
    }
    const std::string mode = argc > 1 ? argv[1] : "/dev/video0";
    const bool fromFile = mode == "--file";
    if ((fromFile && (argc < 3 || argc > 4)) || (!fromFile && argc > 3) ||
        mode == "--help" || mode == "-h") {
        LOG_INFO << "Usage: pi_stream --file <path> [ip] | pi_stream [--test|device] [ip]";
        return (mode == "--help" || mode == "-h") ? 0 : 2;
    }
    const std::string input = fromFile ? argv[2] : mode;
    const int ipIndex = fromFile ? 3 : 2;
    const std::string ip = argc > ipIndex ? argv[ipIndex] : "127.0.0.1";
    LOG_INFO << "Starting pi_stream input=" << input;
    JpegBuffer buffer;
    HttpServer server(ip, 8080);
    std::atomic_bool failed{false};
    std::thread producer([&] {
        try {
            auto source = createVideoSource(mode, input);
            produce(*source, buffer);
        } catch (const std::exception& e) {
            LOG_ERROR << e.what();
            failed = true;
        }
        stop = true;
    });
    try {
        server.run(buffer, stop);
    } catch (const std::exception& e) {
        LOG_ERROR << e.what();
        failed = true;
        stop = true;
    }
    producer.join();
    LOG_INFO << "Stopping pi_stream status=" << (failed ? 1 : 0);
    if (!logger.flush()) {
        LOG_WARN << "Could not flush log output";
    }
    return failed ? 1 : 0;
}
};