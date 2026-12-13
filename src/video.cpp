#include "video.hpp"
#include "logging.hpp"
#include <cstring>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <stdexcept>
#include <thread>

extern "C" {
#include <libavdevice/avdevice.h>
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libswscale/swscale.h>
}

namespace hailo_edge_ai {
namespace {

void check(int result, const char* operation) {
    if (result < 0) {
        char message[AV_ERROR_MAX_STRING_SIZE]{};
        av_strerror(result, message, sizeof(message));
        throw std::runtime_error(std::string(operation) + ": " + message);
    }
}

} // namespace

using namespace std::chrono_literals;

struct CameraSource::Impl {
    AVFormatContext* ctx = avformat_alloc_context();
    AVPacket* packet = av_packet_alloc();
    AVDictionary* options = nullptr;

    ~Impl() {
        av_packet_free(&packet);
        avformat_close_input(&ctx);
        av_dict_free(&options);
    }
};

CameraSource::CameraSource(const std::string& device, const std::atomic_bool& stop)
    : VideoSource(stop), device(device) {
    avdevice_register_all();
}

CameraSource::~CameraSource() = default;

void CameraSource::open() {
    p = std::make_unique<Impl>();
    if (!p->ctx || !p->packet)
        throw std::bad_alloc();
    const auto* input = av_find_input_format("v4l2");
    if (!input)
        throw std::runtime_error("FFmpeg lacks v4l2 input");
    p->ctx->interrupt_callback.callback = [](void* flag) -> int {
        return static_cast<const std::atomic_bool*>(flag)->load();
    };
    p->ctx->interrupt_callback.opaque = const_cast<std::atomic_bool*>(&stop);
    check(av_dict_set(&p->options, "input_format", "yuyv422", 0), "format");
    check(av_dict_set(&p->options, "video_size", "640x480", 0), "size");
    check(av_dict_set(&p->options, "framerate", "30", 0), "fps");
    check(avformat_open_input(&p->ctx, device.c_str(), input, &p->options), "open camera");
    if (!p->ctx->nb_streams)
        throw std::runtime_error("No video stream");
    const auto* c = p->ctx->streams[0]->codecpar;
    if (c->codec_id != AV_CODEC_ID_RAWVIDEO || c->format != AV_PIX_FMT_YUYV422 ||
        c->width != Frame::width || c->height != Frame::height)
        throw std::runtime_error("Expected raw YUYV422 640x480");
}

// The camera already outputs raw pixels. Release its V4L2 buffer immediately.
void CameraSource::capture(Frame& f) {
    auto* pkt = p->packet;
    check(av_read_frame(p->ctx, pkt), "camera read");
    f.received = Clock::now();
    if (pkt->stream_index != 0 || pkt->size != int(f.yuyv.size()) ||
        (pkt->flags & AV_PKT_FLAG_CORRUPT)) {
        av_packet_unref(pkt);
        throw std::runtime_error("Unexpected packet, expected packed 640x480 YUYV");
    }
    std::memcpy(f.yuyv.data(), pkt->data, pkt->size);
    av_packet_unref(pkt);
    ++f.id;
}

bool CameraSource::read(Frame& frame) {
    while (!stop) {
        try {
            if (!p) {
                open();
                LOG_INFO << "Camera opened: " << device;
            }
            capture(frame);
            return true;
        } catch (const std::runtime_error& error) {
            p.reset();
            if (stop)
                break;
            LOG_WARN << error.what() << "; retry in 2s";
            for (int i = 0; i < 20 && !stop; ++i)
                std::this_thread::sleep_for(100ms);
        }
    }
    return false;
}

struct FileSource::Impl {
    AVFormatContext* format = nullptr;
    AVCodecContext* decoder = nullptr;
    AVPacket* packet = av_packet_alloc();
    AVFrame* picture = av_frame_alloc();
    SwsContext* scaler = nullptr;
    AVStream* stream = nullptr;
    bool draining = false;

    Clock::time_point started;
    double position = 0;
    double frameInterval = 1.0 / 30;
    int64_t lastTimestamp = AV_NOPTS_VALUE;

    ~Impl() {
        sws_freeContext(scaler);
        av_frame_free(&picture);
        av_packet_free(&packet);
        avcodec_free_context(&decoder);
        avformat_close_input(&format);
    }

    bool waitUntil(double seconds, const std::atomic_bool& stop) const {
        using Seconds = std::chrono::duration<double>;
        while (!stop) {
            const Seconds remaining = Seconds(seconds) - (Clock::now() - started);
            if (remaining <= Seconds::zero())
                return true;
            std::this_thread::sleep_for(std::min(remaining, Seconds(0.02)));
        }
        return false;
    }

    void convert(Frame& output) {
        const auto sar = av_guess_sample_aspect_ratio(format, stream, picture);
        double aspect = static_cast<double>(picture->width) / picture->height;
        if (sar.num > 0 && sar.den > 0)
            aspect *= av_q2d(sar);

        // YUYV stores two pixels per chroma pair. Keep the left inset even.
        int width = Frame::width;
        int height = Frame::height;
        if (aspect > static_cast<double>(width) / height) {
            height = std::max(1, static_cast<int>(std::lround(width / aspect)));
        } else {
            width = std::clamp(4 * static_cast<int>(std::lround(height * aspect / 4)),
                               4, Frame::width);
        }

        scaler = sws_getCachedContext(scaler, picture->width, picture->height,
                                      static_cast<AVPixelFormat>(picture->format),
                                      width, height, AV_PIX_FMT_YUYV422, SWS_BILINEAR,
                                      nullptr, nullptr, nullptr);
        if (!scaler)
            throw std::runtime_error("Could not create file video scaler");

        if (width != Frame::width || height != Frame::height) {
            for (std::size_t i = 0; i < output.yuyv.size(); i += 2) {
                output.yuyv[i] = 16;
                output.yuyv[i + 1] = 128;
            }
        }
        const int left = (Frame::width - width) / 2;
        const int top = (Frame::height - height) / 2;
        uint8_t* planes[4] = {output.yuyv.data() + top * Frame::stride + left * 2};
        const int strides[4] = {Frame::stride};
        if (sws_scale(scaler, picture->data, picture->linesize, 0, picture->height,
                      planes, strides) != height)
            throw std::runtime_error("Incomplete file video conversion");
    }
};

FileSource::FileSource(const std::string& path, const std::atomic_bool& stop)
    : VideoSource(stop), p(std::make_unique<Impl>()) {
    // Make relative paths absolute so FFmpeg always treats them as local paths.
    const auto absolute = std::filesystem::absolute(path);
    if (!std::filesystem::is_regular_file(absolute))
        throw std::runtime_error("Not a regular video file: " + path);
    if (!p->packet || !p->picture)
        throw std::bad_alloc();

    AVDictionary* options = nullptr;
    check(av_dict_set(&options, "protocol_whitelist", "file", 0), "Set input protocol");
    const int opened = avformat_open_input(&p->format, absolute.c_str(), nullptr, &options);
    av_dict_free(&options);
    check(opened, "Open video file");
    check(avformat_find_stream_info(p->format, nullptr), "Read video stream information");

    const AVCodec* codec = nullptr;
    const int index = av_find_best_stream(p->format, AVMEDIA_TYPE_VIDEO, -1, -1, &codec, 0);
    check(index, "Find video stream");
    p->stream = p->format->streams[index];
    p->decoder = avcodec_alloc_context3(codec);
    if (!p->decoder)
        throw std::bad_alloc();
    check(avcodec_parameters_to_context(p->decoder, p->stream->codecpar), "Copy video parameters");
    p->decoder->pkt_timebase = p->stream->time_base;
    check(avcodec_open2(p->decoder, codec, nullptr), "Open video decoder");

    const double fps = av_q2d(av_guess_frame_rate(p->format, p->stream, nullptr));
    if (std::isfinite(fps) && fps > 0)
        p->frameInterval = 1 / fps;
    LOG_INFO << "Video file opened: " << path;
}

FileSource::~FileSource() = default;

bool FileSource::read(Frame& frame) {
    while (!stop) {
        const int result = avcodec_receive_frame(p->decoder, p->picture);
        if (result == AVERROR_EOF) {
            // Keep the last displayed frame available for its playback interval.
            if (frame.id == 0)
                throw std::runtime_error("Video file contains no decoded frames");
            if (p->waitUntil(p->position + p->frameInterval, stop)) {
                LOG_INFO << "End of video file. Decoded " << frame.id << " frames";
            }
            return false;
        }
        if (result != AVERROR(EAGAIN)) {
            check(result, "Decode video frame");
            const int64_t pts = p->picture->best_effort_timestamp;
            if (frame.id == 0) {
                p->started = Clock::now();
            } else if (pts != AV_NOPTS_VALUE && p->lastTimestamp != AV_NOPTS_VALUE &&
                       pts >= p->lastTimestamp) {
                p->position += (static_cast<double>(pts) - p->lastTimestamp) *
                               av_q2d(p->stream->time_base);
            } else {
                p->position += p->frameInterval;
            }
            p->lastTimestamp = pts;
            if (!p->waitUntil(p->position, stop))
                return false;

            frame.received = Clock::now();
            p->convert(frame);
            ++frame.id;
            return true;
        }

        if (p->draining)
            throw std::runtime_error("Video decoder requested input after end of file");

        const int read = av_read_frame(p->format, p->packet);
        if (read == AVERROR_EOF) {
            check(avcodec_send_packet(p->decoder, nullptr), "Drain video decoder");
            p->draining = true;
        } else {
            check(read, "Read video packet");
            if (p->packet->stream_index == p->stream->index) {
                const int sent = avcodec_send_packet(p->decoder, p->packet);
                av_packet_unref(p->packet);
                check(sent, "Send video packet");
            } else {
                av_packet_unref(p->packet);
            }
        }
    }
    return false;
}

TestSource::TestSource(const std::atomic_bool& stop)
    : VideoSource(stop), next(Clock::now()) {}

bool TestSource::read(Frame& frame) {
    if (stop)
        return false;
    std::this_thread::sleep_until(next);
    if (stop)
        return false;
    next += 33333us;
    ++frame.id;
    frame.received = Clock::now();
    for (int y = 0; y < Frame::height; ++y) {
        for (int x = 0; x < Frame::width; ++x) {
            const int i = y * Frame::stride + x * 2;
            frame.yuyv[i] = 16 + (x + frame.id * 4) % 220;
            frame.yuyv[i + 1] = 128;
        }
    }
    return true;
}

} // namespace hailo_edge_ai
