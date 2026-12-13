#include "jpeg.hpp"
#include <utility>

#ifndef HTTP_ONLY
#include <stdexcept>
extern "C" {
#include <libavcodec/avcodec.h>
#include <libswscale/swscale.h>
}
#endif

namespace hailo_edge_ai {

using namespace std::chrono_literals;

void JpegBuffer::publish(Bytes jpeg) {
    auto image = std::make_shared<const Bytes>(std::move(jpeg));
    {
        std::lock_guard<std::mutex> lock(mu);
        data = std::move(image);
        ++seq;
    }
    cv.notify_one();
}

std::shared_ptr<const Bytes> JpegBuffer::wait(uint64_t& last) {
    std::unique_lock<std::mutex> lock(mu);
    if (!cv.wait_for(lock, 250ms, [&] {
            return last != seq;
        }))
        return {};
    last = seq;
    return data;
}

#ifndef HTTP_ONLY
static void check(int code, const char* operation) {
    if (code >= 0)
        return;
    char msg[AV_ERROR_MAX_STRING_SIZE]{};
    av_strerror(code, msg, sizeof(msg));
    throw std::runtime_error(std::string(operation) + ": " + msg);
}

struct JpegEncoder::Impl {
    AVCodecContext* ctx = nullptr;
    AVFrame* frame = av_frame_alloc();
    AVPacket* pkt = av_packet_alloc();
    SwsContext* sws = nullptr;
    int64_t pts = 0;

    ~Impl() {
        sws_freeContext(sws);
        av_packet_free(&pkt);
        av_frame_free(&frame);
        avcodec_free_context(&ctx);
    }
};

JpegEncoder::~JpegEncoder() = default;

JpegEncoder::JpegEncoder() : p(std::make_unique<Impl>()) {
    const auto* codec = avcodec_find_encoder(AV_CODEC_ID_MJPEG);
    if (!codec)
        throw std::runtime_error("Missing MJPEG encoder");
    auto* c = p->ctx = avcodec_alloc_context3(codec);
    auto* f = p->frame;
    if (!c || !f || !p->pkt)
        throw std::bad_alloc();
    c->width = f->width = Frame::width;
    c->height = f->height = Frame::height;
    c->pix_fmt = AV_PIX_FMT_YUV422P;
    c->color_range = f->color_range = AVCOL_RANGE_JPEG;
    f->format = c->pix_fmt;
    c->time_base = {1, 15};
    c->flags |= AV_CODEC_FLAG_QSCALE;
    c->global_quality = f->quality = 5 * FF_QP2LAMBDA;
    check(avcodec_open2(c, codec, nullptr), "open JPEG");
    check(av_frame_get_buffer(f, 32), "allocate pixels");
    p->sws = sws_getContext(c->width, c->height, AV_PIX_FMT_YUYV422, c->width, c->height,
                            c->pix_fmt, SWS_BILINEAR, nullptr, nullptr, nullptr);
    if (!p->sws)
        throw std::runtime_error("sws_getContext failed");
    const int* matrix = sws_getCoefficients(SWS_CS_DEFAULT);
    check(sws_setColorspaceDetails(p->sws, matrix, 0, matrix, 1, 0, 65536, 65536), "range");
}

Bytes JpegEncoder::encode(const Frame& in) {
    auto* f = p->frame;
    check(av_frame_make_writable(f), "writable pixels");
    const uint8_t* src[4] = {in.yuyv.data()};
    int lines[4] = {Frame::stride};
    if (sws_scale(p->sws, src, lines, 0, f->height, f->data, f->linesize) != f->height)
        throw std::runtime_error("Incomplete pixel conversion");
    f->pts = p->pts++;
    check(avcodec_send_frame(p->ctx, f), "send JPEG");
    check(avcodec_receive_packet(p->ctx, p->pkt), "receive JPEG");
    Bytes result(p->pkt->data, p->pkt->data + p->pkt->size);
    av_packet_unref(p->pkt);
    return result;
}

#endif

} // namespace hailo_edge_ai
