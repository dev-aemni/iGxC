#include "common.hpp"

#include <sys/stat.h>
#include <unistd.h>
#include <cstdio>
#include <fstream>
#include <iostream>

#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

#define NANOSVG_IMPLEMENTATION
#include "nanosvg.h"
#define NANOSVGRAST_IMPLEMENTATION
#include "nanosvgrast.h"

#ifndef _WIN32
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/imgutils.h>
#include <libavutil/opt.h>
#include <libswresample/swresample.h>
#include <libswscale/swscale.h>
}
#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#if LIBAVUTIL_VERSION_MAJOR >= 58 || (LIBAVUTIL_VERSION_MAJOR == 57 && LIBAVUTIL_VERSION_MINOR >= 28)
#define IGXC_NEW_CH_LAYOUT 1
#else
#define IGXC_NEW_CH_LAYOUT 0
#endif
#endif

namespace {

inline uint8_t clamp_u8(double v) {
    if (v <= 0.0) return 0;
    if (v >= 255.0) return 255;
    return static_cast<uint8_t>(v + 0.5);
}

void rgb_to_hsv(double r, double g, double b, double& h, double& s, double& v) {
    double mx = std::max(r, std::max(g, b));
    double mn = std::min(r, std::min(g, b));
    double d = mx - mn;
    v = mx;
    s = (mx > 1e-6) ? (d / mx) : 0.0;
    if (d <= 1e-6) h = 0.0;
    else if (mx == r) h = 60.0 * std::fmod(((g - b) / d), 6.0);
    else if (mx == g) h = 60.0 * (((b - r) / d) + 2.0);
    else h = 60.0 * (((r - g) / d) + 4.0);
    if (h < 0.0) h += 360.0;
}

void hsv_to_rgb(double h, double s, double v, double& r, double& g, double& b) {
    h = std::fmod(h, 360.0);
    if (h < 0.0) h += 360.0;
    double c = v * s;
    double x = c * (1.0 - std::fabs(std::fmod(h / 60.0, 2.0) - 1.0));
    double m = v - c;
    double r1 = 0, g1 = 0, b1 = 0;
    if (h < 60.0) { r1 = c; g1 = x; }
    else if (h < 120.0) { r1 = x; g1 = c; }
    else if (h < 180.0) { g1 = c; b1 = x; }
    else if (h < 240.0) { g1 = x; b1 = c; }
    else if (h < 300.0) { r1 = x; b1 = c; }
    else { r1 = c; b1 = x; }
    r = r1 + m; g = g1 + m; b = b1 + m;
}

bool has_active_filters(const AppOptions& o) {
    return (std::fabs(o.brightness) > 1e-4 ||
            std::fabs(o.darkness) > 1e-4 ||
            std::fabs(o.contrast - 1.0) > 1e-4 ||
            std::fabs(o.saturation - 1.0) > 1e-4 ||
            std::fabs(o.hue_deg) > 1e-4 ||
            std::fabs(o.value_mul - 1.0) > 1e-4 ||
            std::fabs(o.sepia) > 1e-4 ||
            o.invert ||
            o.has_tint);
}

}  // namespace

void apply_filters(RgbaFrame& frame, const AppOptions& o) {
    if (!has_active_filters(o)) return;

    const bool do_hsv = (std::fabs(o.hue_deg) > 1e-4 ||
                         std::fabs(o.saturation - 1.0) > 1e-4 ||
                         std::fabs(o.value_mul - 1.0) > 1e-4);
    const double dark_mul = std::max(0.0, 1.0 - o.darkness);
    const double tr = o.tint_r / 255.0;
    const double tg = o.tint_g / 255.0;
    const double tb = o.tint_b / 255.0;
    const double ts = std::max(0.0, std::min(1.0, o.tint_strength));

    uint8_t* px = frame.pixels.data();
    const size_t n = frame.pixels.size();
    for (size_t i = 0; i < n; i += 4) {
        double r = px[i + 0] / 255.0;
        double g = px[i + 1] / 255.0;
        double b = px[i + 2] / 255.0;

        if (do_hsv) {
            double h, s, v;
            rgb_to_hsv(r, g, b, h, s, v);
            h += o.hue_deg;
            s = std::max(0.0, std::min(1.0, s * o.saturation));
            v = std::max(0.0, std::min(1.0, v * o.value_mul));
            hsv_to_rgb(h, s, v, r, g, b);
        }

        if (std::fabs(o.contrast - 1.0) > 1e-4) {
            r = (r - 0.5) * o.contrast + 0.5;
            g = (g - 0.5) * o.contrast + 0.5;
            b = (b - 0.5) * o.contrast + 0.5;
        }

        if (std::fabs(o.brightness) > 1e-4) {
            r += o.brightness; g += o.brightness; b += o.brightness;
        }

        if (std::fabs(o.darkness) > 1e-4) {
            r *= dark_mul; g *= dark_mul; b *= dark_mul;
        }

        if (o.sepia > 1e-4) {
            double sr = r * 0.393 + g * 0.769 + b * 0.189;
            double sg = r * 0.349 + g * 0.686 + b * 0.168;
            double sb = r * 0.272 + g * 0.534 + b * 0.131;
            double sp = std::max(0.0, std::min(1.0, o.sepia));
            r = r * (1.0 - sp) + sr * sp;
            g = g * (1.0 - sp) + sg * sp;
            b = b * (1.0 - sp) + sb * sp;
        }

        if (o.has_tint) {
            r = r * (1.0 - ts) + tr * ts;
            g = g * (1.0 - ts) + tg * ts;
            b = b * (1.0 - ts) + tb * ts;
        }

        if (o.invert) {
            r = 1.0 - r; g = 1.0 - g; b = 1.0 - b;
        }

        px[i + 0] = clamp_u8(r * 255.0);
        px[i + 1] = clamp_u8(g * 255.0);
        px[i + 2] = clamp_u8(b * 255.0);
    }
}

std::vector<uint8_t> resize_rgba_bilinear(const uint8_t* src, int src_w, int src_h,
                                          int dst_w, int dst_h) {
    std::vector<uint8_t> dst(static_cast<size_t>(dst_w) * dst_h * 4);
    if (src_w == dst_w && src_h == dst_h) {
        std::memcpy(dst.data(), src, dst.size());
        return dst;
    }

    const float scale_x = static_cast<float>(src_w) / static_cast<float>(dst_w);
    const float scale_y = static_cast<float>(src_h) / static_cast<float>(dst_h);

    for (int y = 0; y < dst_h; ++y) {
        float fy = (y + 0.5f) * scale_y - 0.5f;
        fy = std::max(0.0f, std::min(fy, static_cast<float>(src_h - 1)));
        int y0 = static_cast<int>(fy);
        int y1 = std::min(y0 + 1, src_h - 1);
        float wy1 = fy - y0;
        float wy0 = 1.0f - wy1;

        for (int x = 0; x < dst_w; ++x) {
            float fx = (x + 0.5f) * scale_x - 0.5f;
            fx = std::max(0.0f, std::min(fx, static_cast<float>(src_w - 1)));
            int x0 = static_cast<int>(fx);
            int x1 = std::min(x0 + 1, src_w - 1);
            float wx1 = fx - x0;
            float wx0 = 1.0f - wx1;

            const uint8_t* p00 = src + (static_cast<size_t>(y0) * src_w + x0) * 4;
            const uint8_t* p10 = src + (static_cast<size_t>(y0) * src_w + x1) * 4;
            const uint8_t* p01 = src + (static_cast<size_t>(y1) * src_w + x0) * 4;
            const uint8_t* p11 = src + (static_cast<size_t>(y1) * src_w + x1) * 4;

            uint8_t* out = dst.data() + (static_cast<size_t>(y) * dst_w + x) * 4;
            for (int c = 0; c < 4; ++c) {
                float val =
                    (p00[c] * wx0 + p10[c] * wx1) * wy0 +
                    (p01[c] * wx0 + p11[c] * wx1) * wy1;
                out[c] = static_cast<uint8_t>(std::max(0.0f, std::min(255.0f, val + 0.5f)));
            }
        }
    }
    return dst;
}

void apply_transforms(RgbaFrame& frame, bool flip_h, bool flip_v, int rotate_deg) {
    int w = frame.width;
    int h = frame.height;
    if (w <= 0 || h <= 0) return;

    if (flip_h) {
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w / 2; ++x) {
                uint8_t* a = frame.pixels.data() + (static_cast<size_t>(y) * w + x) * 4;
                uint8_t* b = frame.pixels.data() + (static_cast<size_t>(y) * w + (w - 1 - x)) * 4;
                for (int c = 0; c < 4; ++c) std::swap(a[c], b[c]);
            }
        }
    }

    if (flip_v) {
        for (int y = 0; y < h / 2; ++y) {
            uint8_t* row_a = frame.pixels.data() + static_cast<size_t>(y) * w * 4;
            uint8_t* row_b = frame.pixels.data() + static_cast<size_t>(h - 1 - y) * w * 4;
            for (int i = 0; i < w * 4; ++i) std::swap(row_a[i], row_b[i]);
        }
    }

    rotate_deg = ((rotate_deg % 360) + 360) % 360;
    if (rotate_deg == 90 || rotate_deg == 270) {
        std::vector<uint8_t> rot(frame.pixels.size());
        int nw = h, nh = w;
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                int nx = (rotate_deg == 90) ? (h - 1 - y) : y;
                int ny = (rotate_deg == 90) ? x : (w - 1 - x);
                const uint8_t* src = frame.pixels.data() + (static_cast<size_t>(y) * w + x) * 4;
                uint8_t* dst = rot.data() + (static_cast<size_t>(ny) * nw + nx) * 4;
                std::memcpy(dst, src, 4);
            }
        }
        frame.pixels = std::move(rot);
        frame.width = nw;
        frame.height = nh;
    } else if (rotate_deg == 180) {
        std::vector<uint8_t> rot(frame.pixels.size());
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                int nx = w - 1 - x;
                int ny = h - 1 - y;
                const uint8_t* src = frame.pixels.data() + (static_cast<size_t>(y) * w + x) * 4;
                uint8_t* dst = rot.data() + (static_cast<size_t>(ny) * w + nx) * 4;
                std::memcpy(dst, src, 4);
            }
        }
        frame.pixels = std::move(rot);
    }
}

void compute_target_size(int nat_w, int nat_h, const AppOptions& opts,
                         int& out_w, int& out_h) {
    if (nat_w <= 0) nat_w = 1;
    if (nat_h <= 0) nat_h = 1;

    if (!opts.has_size) {
        out_w = nat_w;
        out_h = nat_h;
    } else if (opts.is_ratio) {
        double rw = static_cast<double>(opts.req_w);
        double rh = static_cast<double>(opts.req_h);
        double scale = std::min(static_cast<double>(nat_w) / rw,
                                static_cast<double>(nat_h) / rh);
        out_w = std::max(1, static_cast<int>(std::round(rw * scale)));
        out_h = std::max(1, static_cast<int>(std::round(rh * scale)));
    } else {
        int rw = opts.req_w;
        int rh = opts.req_h;
        if (rw > 0 && rh <= 0) {
            out_w = rw;
            out_h = std::max(1, static_cast<int>(std::round(static_cast<double>(rw) * nat_h / nat_w)));
        } else if (rh > 0 && rw <= 0) {
            out_h = rh;
            out_w = std::max(1, static_cast<int>(std::round(static_cast<double>(rh) * nat_w / nat_h)));
        } else if (opts.keep_aspect) {
            double sx = static_cast<double>(rw) / nat_w;
            double sy = static_cast<double>(rh) / nat_h;
            double s = std::min(sx, sy);
            out_w = std::max(1, static_cast<int>(std::round(nat_w * s)));
            out_h = std::max(1, static_cast<int>(std::round(nat_h * s)));
        } else {
            out_w = rw;
            out_h = rh;
        }
    }

    if (opts.zoom_factor != 1.0 && opts.zoom_factor > 0.0) {
        out_w = std::max(1, static_cast<int>(std::round(out_w * opts.zoom_factor)));
        out_h = std::max(1, static_cast<int>(std::round(out_h * opts.zoom_factor)));
    }
}

namespace {

bool read_all_bytes(const std::string& path, std::vector<unsigned char>& out) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file) return false;
    std::streamsize sz = file.tellg();
    if (sz <= 0) return false;
    file.seekg(0, std::ios::beg);
    out.resize(static_cast<size_t>(sz));
    return static_cast<bool>(file.read(reinterpret_cast<char*>(out.data()), sz));
}

bool is_gif_bytes(const std::vector<unsigned char>& buf) {
    return buf.size() >= 6 &&
           (std::memcmp(buf.data(), "GIF87a", 6) == 0 ||
            std::memcmp(buf.data(), "GIF89a", 6) == 0);
}

bool is_svg_file(const std::string& path, const std::vector<unsigned char>& buf) {
    auto pos = path.find_last_of('.');
    if (pos != std::string::npos) {
        std::string ext = path.substr(pos + 1);
        for (char& c : ext) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
        if (ext == "svg") return true;
    }
    std::string head(reinterpret_cast<const char*>(buf.data()), std::min<size_t>(buf.size(), 512));
    return head.find("<svg") != std::string::npos;
}

class RasterImageSource : public MediaSource {
public:
    std::vector<RgbaFrame> frames;
    int nat_w = 0;
    int nat_h = 0;

    bool is_video() const override { return false; }
    bool is_animated() const override { return frames.size() > 1; }
    int natural_width() const override { return nat_w; }
    int natural_height() const override { return nat_h; }
    int frame_count() const override { return static_cast<int>(frames.size()); }

    bool get_frame(int index, int target_w, int target_h, RgbaFrame& out) override {
        if (frames.empty()) return false;
        const auto& src = frames[static_cast<size_t>(index) % frames.size()];
        out.width = target_w;
        out.height = target_h;
        out.delay_ms = src.delay_ms;
        out.pixels = resize_rgba_bilinear(src.pixels.data(), src.width, src.height,
                                          target_w, target_h);
        return true;
    }
};

class SvgImageSource : public MediaSource {
public:
    NSVGimage* svg = nullptr;
    NSVGrasterizer* rast = nullptr;
    AppOptions opts;
    int nat_w = 256;
    int nat_h = 256;

    ~SvgImageSource() override {
        if (rast) nsvgDeleteRasterizer(rast);
        if (svg) nsvgDelete(svg);
    }

    bool is_video() const override { return false; }
    bool is_animated() const override { return false; }
    int natural_width() const override {
        return (opts.rotate_deg == 90 || opts.rotate_deg == 270) ? nat_h : nat_w;
    }
    int natural_height() const override {
        return (opts.rotate_deg == 90 || opts.rotate_deg == 270) ? nat_w : nat_h;
    }
    int frame_count() const override { return 1; }

    bool get_frame(int, int target_w, int target_h, RgbaFrame& out) override {
        if (!svg || !rast) return false;
        int unrot_w = (opts.rotate_deg == 90 || opts.rotate_deg == 270) ? target_h : target_w;
        int unrot_h = (opts.rotate_deg == 90 || opts.rotate_deg == 270) ? target_w : target_h;

        float sx = static_cast<float>(unrot_w) / std::max(1.0f, svg->width);
        float sy = static_cast<float>(unrot_h) / std::max(1.0f, svg->height);
        float scale = std::max(sx, sy);

        int rw = std::max(1, static_cast<int>(std::ceil(svg->width * scale)));
        int rh = std::max(1, static_cast<int>(std::ceil(svg->height * scale)));
        std::vector<uint8_t> tmp(static_cast<size_t>(rw) * rh * 4, 0);
        nsvgRasterize(rast, svg, 0.0f, 0.0f, scale, tmp.data(), rw, rh, rw * 4);

        RgbaFrame frame;
        frame.width = unrot_w;
        frame.height = unrot_h;
        frame.delay_ms = 100;
        frame.pixels = resize_rgba_bilinear(tmp.data(), rw, rh, unrot_w, unrot_h);
        apply_transforms(frame, opts.flip_h, opts.flip_v, opts.rotate_deg);
        apply_filters(frame, opts);
        out = std::move(frame);
        return true;
    }
};

#ifndef _WIN32
class FfmpegVideoSource : public MediaSource {
public:
    AVFormatContext* fmt = nullptr;
    AVCodecContext* vdec = nullptr;
    AVCodecContext* adec = nullptr;
    SwsContext* sws = nullptr;
    SwrContext* swr = nullptr;
    int vstream = -1;
    int astream = -1;
    int sws_w = 0;
    int sws_h = 0;

    AVFrame* frame = nullptr;
    AVFrame* aframe = nullptr;
    AVPacket* pkt = nullptr;

    SDL_AudioStream* audio_stream = nullptr;
    bool sdl_audio_init = false;
    std::string temp_file_to_delete;

    AppOptions opts;
    int nat_w = 0;
    int nat_h = 0;
    double fps = 30.0;
    double v_timebase = 1.0 / 30.0;
    int64_t frame_idx = 0;

    std::chrono::steady_clock::time_point play_start;
    std::chrono::steady_clock::time_point pause_start;
    bool started = false;
    bool currently_paused = false;
    double pending_pts = 0.0;
    bool has_pending_frame = false;

    ~FfmpegVideoSource() override {
        if (audio_stream) SDL_DestroyAudioStream(audio_stream);
        if (sdl_audio_init) SDL_QuitSubSystem(SDL_INIT_AUDIO);
        if (sws) sws_freeContext(sws);
        if (swr) swr_free(&swr);
        if (frame) av_frame_free(&frame);
        if (aframe) av_frame_free(&aframe);
        if (pkt) av_packet_free(&pkt);
        if (vdec) avcodec_free_context(&vdec);
        if (adec) avcodec_free_context(&adec);
        if (fmt) avformat_close_input(&fmt);
        if (!temp_file_to_delete.empty()) std::remove(temp_file_to_delete.c_str());
    }

    bool init(const std::string& path, const AppOptions& o, std::string& err) {
        opts = o;
        if (avformat_open_input(&fmt, path.c_str(), nullptr, nullptr) < 0) {
            err = "FFmpeg failed to open file.";
            return false;
        }
        if (avformat_find_stream_info(fmt, nullptr) < 0) {
            err = "FFmpeg failed to find stream info.";
            return false;
        }

        vstream = av_find_best_stream(fmt, AVMEDIA_TYPE_VIDEO, -1, -1, nullptr, 0);
        if (vstream < 0) {
            err = "No video/image stream found.";
            return false;
        }

        AVStream* vs = fmt->streams[vstream];
        const AVCodec* vc = avcodec_find_decoder(vs->codecpar->codec_id);
        if (!vc) {
            err = "Unsupported video codec.";
            return false;
        }
        vdec = avcodec_alloc_context3(vc);
        avcodec_parameters_to_context(vdec, vs->codecpar);
        if (avcodec_open2(vdec, vc, nullptr) < 0) {
            err = "Failed to open video decoder.";
            return false;
        }

        nat_w = vdec->width;
        nat_h = vdec->height;
        v_timebase = av_q2d(vs->time_base);
        AVRational r = av_guess_frame_rate(fmt, vs, nullptr);
        if (r.num > 0 && r.den > 0) fps = av_q2d(r);

        if (opts.volume > 0) {
            astream = av_find_best_stream(fmt, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
            if (astream >= 0) {
                AVStream* as = fmt->streams[astream];
                const AVCodec* ac = avcodec_find_decoder(as->codecpar->codec_id);
                if (ac) {
                    adec = avcodec_alloc_context3(ac);
                    avcodec_parameters_to_context(adec, as->codecpar);
                    if (avcodec_open2(adec, ac, nullptr) == 0) setup_audio();
                    else avcodec_free_context(&adec);
                }
            }
        }

        frame = av_frame_alloc();
        aframe = av_frame_alloc();
        pkt = av_packet_alloc();
        return true;
    }

    void setup_audio() {
        SDL_SetMainReady();
        if (!SDL_InitSubSystem(SDL_INIT_AUDIO)) return;
        sdl_audio_init = true;

#if IGXC_NEW_CH_LAYOUT
        AVChannelLayout out_layout = AV_CHANNEL_LAYOUT_STEREO;
        AVChannelLayout in_layout = adec->ch_layout;
        if (in_layout.order == AV_CHANNEL_ORDER_UNSPEC) {
            av_channel_layout_default(&in_layout, std::max(1, in_layout.nb_channels));
        }
        if (swr_alloc_set_opts2(&swr, &out_layout, AV_SAMPLE_FMT_S16, 44100,
                                &in_layout, adec->sample_fmt, adec->sample_rate,
                                0, nullptr) < 0 || !swr || swr_init(swr) < 0) {
            if (swr) swr_free(&swr);
            return;
        }
#else
        int64_t in_ch = adec->channel_layout ? static_cast<int64_t>(adec->channel_layout)
                                             : av_get_default_channel_layout(adec->channels);
        swr = swr_alloc_set_opts(nullptr, AV_CH_LAYOUT_STEREO, AV_SAMPLE_FMT_S16, 44100,
                                 in_ch, adec->sample_fmt, adec->sample_rate, 0, nullptr);
        if (!swr || swr_init(swr) < 0) {
            if (swr) swr_free(&swr);
            return;
        }
#endif

        SDL_AudioSpec spec{};
        spec.format = SDL_AUDIO_S16;
        spec.channels = 2;
        spec.freq = 44100;
        audio_stream = SDL_OpenAudioDeviceStream(
            SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, &spec, nullptr, nullptr);
        if (audio_stream) SDL_ResumeAudioStreamDevice(audio_stream);
    }

    void queue_audio_frame() {
        if (!swr || !audio_stream) return;
        int out_samples = av_rescale_rnd(
            swr_get_delay(swr, adec->sample_rate) + aframe->nb_samples,
            44100, adec->sample_rate, AV_ROUND_UP);
        if (out_samples <= 0) return;

        std::vector<int16_t> pcm(static_cast<size_t>(out_samples) * 2);
        uint8_t* out_planes[1] = {reinterpret_cast<uint8_t*>(pcm.data())};
        int conv = swr_convert(swr, out_planes, out_samples,
                               const_cast<const uint8_t**>(aframe->data),
                               aframe->nb_samples);
        if (conv <= 0) return;

        float vol = std::max(0, std::min(100, opts.volume)) / 100.0f;
        size_t total = static_cast<size_t>(conv) * 2;
        for (size_t i = 0; i < total; ++i) {
            pcm[i] = static_cast<int16_t>(pcm[i] * vol);
        }
        SDL_PutAudioStreamData(audio_stream, pcm.data(), static_cast<int>(total * sizeof(int16_t)));
    }

    void set_paused(bool paused) override {
        if (paused == currently_paused) return;
        currently_paused = paused;
        if (audio_stream) {
            if (paused) SDL_PauseAudioStreamDevice(audio_stream);
            else SDL_ResumeAudioStreamDevice(audio_stream);
        }
        auto now = std::chrono::steady_clock::now();
        if (paused) pause_start = now;
        else if (started) play_start += (now - pause_start);
    }

    void reset_video() override {
        av_seek_frame(fmt, -1, 0, AVSEEK_FLAG_BACKWARD);
        avcodec_flush_buffers(vdec);
        if (adec) avcodec_flush_buffers(adec);
        if (audio_stream) SDL_ClearAudioStream(audio_stream);
        started = false;
        has_pending_frame = false;
        frame_idx = 0;
    }

    bool is_video() const override { return true; }
    bool is_animated() const override { return true; }
    int natural_width() const override {
        return (opts.rotate_deg == 90 || opts.rotate_deg == 270) ? nat_h : nat_w;
    }
    int natural_height() const override {
        return (opts.rotate_deg == 90 || opts.rotate_deg == 270) ? nat_w : nat_h;
    }
    int frame_count() const override { return 1; }

    bool decode_next_video_frame() {
        while (!has_pending_frame) {
            int r = avcodec_receive_frame(vdec, frame);
            if (r == 0) {
                pending_pts = (frame->pts != AV_NOPTS_VALUE)
                    ? (frame->pts * v_timebase)
                    : (static_cast<double>(frame_idx) / std::max(1.0, fps));
                frame_idx++;
                has_pending_frame = true;
                return true;
            }
            if (r == AVERROR_EOF) return false;

            if (av_read_frame(fmt, pkt) < 0) {
                avcodec_send_packet(vdec, nullptr);
                continue;
            }

            if (pkt->stream_index == vstream) {
                avcodec_send_packet(vdec, pkt);
            } else if (pkt->stream_index == astream && adec) {
                if (avcodec_send_packet(adec, pkt) == 0) {
                    while (avcodec_receive_frame(adec, aframe) == 0) {
                        queue_audio_frame();
                    }
                }
            }
            av_packet_unref(pkt);
        }
        return has_pending_frame;
    }

    void convert_current_frame(int target_w, int target_h, RgbaFrame& out) {
        int unrot_w = (opts.rotate_deg == 90 || opts.rotate_deg == 270) ? target_h : target_w;
        int unrot_h = (opts.rotate_deg == 90 || opts.rotate_deg == 270) ? target_w : target_h;

        if (!sws || sws_w != unrot_w || sws_h != unrot_h) {
            if (sws) sws_freeContext(sws);
            sws = sws_getContext(vdec->width, vdec->height, vdec->pix_fmt,
                                 unrot_w, unrot_h, AV_PIX_FMT_RGBA,
                                 SWS_BILINEAR, nullptr, nullptr, nullptr);
            sws_w = unrot_w;
            sws_h = unrot_h;
        }

        out.width = unrot_w;
        out.height = unrot_h;
        out.delay_ms = std::max(1, static_cast<int>(1000.0 / std::max(1.0, fps)));
        out.pixels.resize(static_cast<size_t>(unrot_w) * unrot_h * 4);

        uint8_t* dst_data[4] = {out.pixels.data(), nullptr, nullptr, nullptr};
        int dst_linesize[4] = {unrot_w * 4, 0, 0, 0};
        sws_scale(sws, frame->data, frame->linesize, 0, vdec->height, dst_data, dst_linesize);
        apply_transforms(out, opts.flip_h, opts.flip_v, opts.rotate_deg);
        apply_filters(out, opts);
    }

    bool get_frame(int, int target_w, int target_h, RgbaFrame& out) override {
        if (!has_pending_frame && !decode_next_video_frame()) {
            reset_video();
            if (!decode_next_video_frame()) return false;
        }
        convert_current_frame(target_w, target_h, out);
        has_pending_frame = false;
        return true;
    }

    bool step_video_next(int target_w, int target_h, double speed,
                         bool paused, RgbaFrame& out,
                         bool& new_frame, bool& loop_finished) override {
        new_frame = false;
        loop_finished = false;
        if (paused) return true;

        if (!has_pending_frame) {
            if (!decode_next_video_frame()) {
                loop_finished = true;
                reset_video();
                if (!decode_next_video_frame()) return false;
            }
        }

        auto now = std::chrono::steady_clock::now();
        if (!started) {
            play_start = now;
            started = true;
        }

        double elapsed = std::chrono::duration<double>(now - play_start).count() * speed;
        if (elapsed >= pending_pts) {
            convert_current_frame(target_w, target_h, out);
            has_pending_frame = false;
            new_frame = true;
        }
        return true;
    }
};
#endif

}  // namespace

MediaSource* open_media_source(const std::string& path, const AppOptions& opts_in,
                               std::string& err_msg) {
    std::vector<unsigned char> bytes;
    if (!read_all_bytes(path, bytes)) {
        err_msg = "Cannot read file '" + path + "'.";
        return nullptr;
    }

    AppOptions opts = opts_in;
    std::string virtual_ext;
    if (is_igxc_data(bytes)) {
        std::vector<unsigned char> payload;
        std::string xml_unused;
        if (!load_igxc_data(bytes, opts_in, opts, payload, virtual_ext, xml_unused, err_msg)) {
            return nullptr;
        }
        bytes = std::move(payload);
    }

    std::string check_name = virtual_ext.empty() ? path : ("embedded" + virtual_ext);

    if (is_svg_file(check_name, bytes)) {
        std::string text(reinterpret_cast<const char*>(bytes.data()), bytes.size());
        NSVGimage* svg = nsvgParse(const_cast<char*>(text.data()), "px", 96.0f);
        if (!svg || svg->width <= 0 || svg->height <= 0) {
            if (svg) nsvgDelete(svg);
            err_msg = "Failed to parse SVG '" + path + "'.";
            return nullptr;
        }
        auto* src = new SvgImageSource();
        src->svg = svg;
        src->rast = nsvgCreateRasterizer();
        src->opts = opts;
        src->nat_w = std::max(1, static_cast<int>(std::round(svg->width)));
        src->nat_h = std::max(1, static_cast<int>(std::round(svg->height)));
        return src;
    }

    int w = 0, h = 0, frames_count = 1, comp = 0;
    int* delays = nullptr;
    unsigned char* decoded = nullptr;

    if (is_gif_bytes(bytes)) {
        decoded = stbi_load_gif_from_memory(
            bytes.data(), static_cast<int>(bytes.size()),
            &delays, &w, &h, &frames_count, &comp, 4);
    } else {
        decoded = stbi_load_from_memory(
            bytes.data(), static_cast<int>(bytes.size()),
            &w, &h, &comp, 4);
        frames_count = 1;
    }

    if (decoded && w > 0 && h > 0 && frames_count > 0) {
        auto* src = new RasterImageSource();
        src->frames.resize(static_cast<size_t>(frames_count));
        size_t fbytes = static_cast<size_t>(w) * h * 4;
        for (int f = 0; f < frames_count; ++f) {
            auto& rf = src->frames[static_cast<size_t>(f)];
            rf.width = w;
            rf.height = h;
            rf.pixels.resize(fbytes);
            std::memcpy(rf.pixels.data(), decoded + static_cast<size_t>(f) * fbytes, fbytes);
            apply_transforms(rf, opts.flip_h, opts.flip_v, opts.rotate_deg);
            apply_filters(rf, opts);
            int d = (delays != nullptr) ? delays[f] : 100;
            if (frames_count > 1 && d <= 10) d = 100;
            rf.delay_ms = d;
        }
        src->nat_w = src->frames[0].width;
        src->nat_h = src->frames[0].height;
        stbi_image_free(decoded);
        if (delays) stbi_image_free(delays);
        return src;
    }

    if (decoded) stbi_image_free(decoded);
    if (delays) stbi_image_free(delays);

#ifndef _WIN32
    std::string open_path = path;
    std::string temp_created;
    if (!virtual_ext.empty()) {
        const char* td = std::getenv("TMPDIR");
        std::string tmp_dir = td ? td : "/tmp";
        temp_created = tmp_dir + "/igxc_tmp_" + std::to_string(getpid()) + virtual_ext;
        std::ofstream tf(temp_created, std::ios::binary);
        if (!tf) {
            err_msg = "Failed creating temp video file.";
            return nullptr;
        }
        tf.write(reinterpret_cast<const char*>(bytes.data()),
                 static_cast<std::streamsize>(bytes.size()));
        tf.close();
        open_path = temp_created;
    }

    auto* vsrc = new FfmpegVideoSource();
    vsrc->temp_file_to_delete = temp_created;
    if (vsrc->init(open_path, opts, err_msg)) {
        return vsrc;
    }
    delete vsrc;
    return nullptr;
#else
    err_msg = "Unsupported media format for '" + path + "'.";
    return nullptr;
#endif
}
