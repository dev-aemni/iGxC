#pragma once

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

struct AppOptions {
    std::vector<std::string> files;
    int req_w = 0;
    int req_h = 0;
    bool has_size = false;
    bool keep_aspect = false;
    bool is_ratio = false;
    bool allow_zoom = false;
    double zoom_factor = 1.0;

    bool has_pos = false;
    int pos_x = 0;
    int pos_y = 0;
    std::string corner;  // tl, tr, bl, br, center

    bool always_on_top = false;
    bool ghost = false;
    float opacity = 1.0f;

    bool has_bg = false;
    uint8_t bg_r = 0;
    uint8_t bg_g = 0;
    uint8_t bg_b = 0;
    bool transparent_bg = true;  // cutout transparency when alpha < 128

    bool flip_h = false;
    bool flip_v = false;
    int rotate_deg = 0;  // 0, 90, 180, 270

    double speed = 1.0;
    int loop_limit = 0;  // 0 = infinite
    double max_seconds = 0.0;
    bool has_time = false;
    double each_seconds = 0.0;
    bool has_each = false;
    bool watch = false;

    int volume = 0;  // 0 = audio OFF by default (0..100)
};

struct RgbaFrame {
    int width = 0;
    int height = 0;
    int delay_ms = 100;
    std::vector<uint8_t> pixels;
};

struct MediaSource {
    virtual ~MediaSource() = default;
    virtual bool is_video() const = 0;
    virtual bool is_animated() const = 0;
    virtual int natural_width() const = 0;
    virtual int natural_height() const = 0;
    virtual int frame_count() const = 0;
    virtual bool get_frame(int index, int target_w, int target_h, RgbaFrame& out) = 0;
    virtual bool step_video_next(int target_w, int target_h, double speed,
                                 bool paused, RgbaFrame& out,
                                 bool& new_frame, bool& loop_finished) {
        (void)target_w; (void)target_h; (void)speed; (void)paused;
        (void)out; (void)new_frame; (void)loop_finished;
        return false;
    }
    virtual void set_paused(bool paused) { (void)paused; }
    virtual void reset_video() {}
};

std::vector<uint8_t> resize_rgba_bilinear(const uint8_t* src, int src_w, int src_h,
                                          int dst_w, int dst_h);

void apply_transforms(RgbaFrame& frame, bool flip_h, bool flip_v, int rotate_deg);

void compute_target_size(int nat_w, int nat_h, const AppOptions& opts,
                         int& out_w, int& out_h);

MediaSource* open_media_source(const std::string& path, const AppOptions& opts,
                               std::string& err_msg);

int run_platform_app(const AppOptions& opts);
