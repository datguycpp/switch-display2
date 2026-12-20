#pragma once
#include "client.hpp"
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavutil/hwcontext.h>
#include <libswscale/swscale.h>
}

// The host starts a fresh Annex B encoder on each connection. Only accept
// the bounded, unchunked HTTP response produced by that endpoint.
class H264Stream {
    std::string header;
    bool ready = false;
public:
    template<class Consume>
    const char* feed(const uint8_t* data, int n, Consume consume) {
        while (!ready && n > 0) {
            header += *data++;
            --n;
            if (header.size() > 8192) return "Oversize HTTP header";
            if (header.size() < 4 || header.compare(header.size()-4, 4, "\r\n\r\n")) continue;
            if (header.find("HTTP/1.0 200 ") != 0 ||
                header.find("\r\nContent-Type: video/h264\r\n") == std::string::npos)
                return "No H.264 stream. Run host/h264.py";
            ready = true;
        }
        return n ? consume(data, n) : nullptr;
    }
};

class H264 {
    AVCodecContext* ctx = nullptr;
    AVCodecParserContext* parser = nullptr;
    AVFrame* frame = av_frame_alloc();
    AVFrame* cpu = av_frame_alloc();
    AVPacket* packet = av_packet_alloc();
    SwsContext* scaler = nullptr;
    std::vector<uint8_t> input;
    std::vector<uint8_t> rgba;
    int pending = 0;

#ifdef __SWITCH__
    static AVPixelFormat selectHardware(AVCodecContext*, const AVPixelFormat* formats) {
        for (; *formats != AV_PIX_FMT_NONE; ++formats)
            if (*formats == AV_PIX_FMT_NVTEGRA) return *formats;
        return AV_PIX_FMT_NONE;
    }
#endif

    template<class Draw>
    const char* decode(Draw draw) {
        if (avcodec_send_packet(ctx, packet) < 0) return "H.264 packet rejected";
        while (true) {
            int result = avcodec_receive_frame(ctx, frame);
            if (result == AVERROR(EAGAIN)) return nullptr;
            if (result < 0) return "H.264 decode failed";
            if (frame->width != 1280 || frame->height != 720) return "Expected 720p video";
            AVFrame* src = frame;
#ifdef __SWITCH__
            if (frame->format != AV_PIX_FMT_NVTEGRA) return "NVDEC format unavailable";
            if (av_hwframe_transfer_data(cpu, frame, 0) < 0) return "Tegra frame transfer failed";
            src = cpu;
#endif
            scaler = sws_getCachedContext(scaler, 1280, 720, AVPixelFormat(src->format),
                                          1280, 720, AV_PIX_FMT_RGBA, SWS_FAST_BILINEAR,
                                          nullptr, nullptr, nullptr);
            if (!scaler) return "Video conversion unavailable";
            uint8_t* dst[] = {rgba.data(), nullptr, nullptr, nullptr};
            int stride[] = {1280 * 4, 0, 0, 0};
            if (sws_scale(scaler, src->data, src->linesize, 0, 720, dst, stride) != 720)
                return "RGBA conversion failed";
            av_frame_unref(cpu);
            av_frame_unref(frame);
            draw(rgba.data());
        }
    }

public:
    H264() = default;
    H264(const H264&) = delete;
    H264& operator=(const H264&) = delete;
    ~H264() {
        sws_freeContext(scaler);
        av_frame_free(&cpu);
        av_frame_free(&frame);
        av_packet_free(&packet);
        if (parser) av_parser_close(parser);
        avcodec_free_context(&ctx);
    }

    const char* open() {
        auto codec = avcodec_find_decoder(AV_CODEC_ID_H264);
        parser = av_parser_init(AV_CODEC_ID_H264);
        ctx = avcodec_alloc_context3(codec);
        if (!codec || !parser || !ctx || !cpu || !frame || !packet) return "Decoder setup failed";
        ctx->thread_count = 1;
        ctx->max_pixels = 1280 * 736;
        ctx->flags |= AV_CODEC_FLAG_LOW_DELAY;
#ifdef __SWITCH__
        if (av_hwdevice_ctx_create(&ctx->hw_device_ctx, AV_HWDEVICE_TYPE_NVTEGRA,
                                   nullptr, nullptr, 0) < 0) return "NVDEC unavailable. Try MJPEG";
        ctx->get_format = selectHardware;
#endif
        if (avcodec_open2(ctx, codec, nullptr) < 0) return "Cannot open H.264 decoder";
        rgba.resize(1280 * 720 * 4);
        return nullptr;
    }

    template<class Draw>
    const char* feed(const uint8_t* bytes, int n, Draw draw) {
        // FFmpeg requires zero padding even for the final partial network read.
        input.assign(bytes, bytes+n);
        input.resize(n + AV_INPUT_BUFFER_PADDING_SIZE, 0);
        auto data = input.data();
        while (n > 0) {
            int used = av_parser_parse2(parser, ctx, &packet->data, &packet->size,
                                        data, n, AV_NOPTS_VALUE, AV_NOPTS_VALUE, -1);
            if (used < 0 || (!used && !packet->size)) return "Invalid H.264 data";
            pending += used;
            if (pending > 4*1024*1024) return "Oversize H.264 frame";
            if (packet->size) {
                pending = 0;
                if (auto error = decode(draw)) return error;
                av_packet_unref(packet);
            }
            data += used;
            n -= used;
        }
        return nullptr;
    }
};

template<class Running, class Draw>
const char* viewH264(const char* ip, unsigned port, Running running, Draw draw, const char* extra = "") {
    H264 decoder;
    if (auto error = decoder.open()) return error;
    H264Stream stream;
    return receiveStream(ip, port, "h264", running, [&](const uint8_t* data, int n) {
        return stream.feed(data, n, [&](const uint8_t* body, int size) {
            return decoder.feed(body, size, draw);
        });
    }, extra);
}
