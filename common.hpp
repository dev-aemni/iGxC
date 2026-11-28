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
    bool transparent_bg = true;

    bool flip_h = false;
    bool flip_v = false;
    int rotate_deg = 0;

    double speed = 1.0;
    int loop_limit = 0;
    double max_seconds = 0.0;
    bool has_time = false;
    double each_seconds = 0.0;
    bool has_each = false;
    bool watch = false;

    int volume = 0;  // 0 = audio OFF by default (0..100)

    // Color & filter effects
    double brightness = 0.0;   // -1.0 .. 1.0
    double darkness = 0.0;     // 0.0 .. 1.0
    double contrast = 1.0;     // 0.0 .. 3.0+
    double saturation = 1.0;   // 0.0 .. 3.0+
    double hue_deg = 0.0;      // -360 .. 360
    double value_mul = 1.0;    // HSV V multiplier
    double sepia = 0.0;        // 0.0 .. 1.0
    bool invert = false;
    bool has_tint = false;
    uint8_t tint_r = 0;
    uint8_t tint_g = 0;
    uint8_t tint_b = 0;
    double tint_strength = 0.35;

    // .igxc compilation / inspection
    std::string compile_out;
    bool inspect_igxc = false;

    // Track CLI overrides when loading .igxc files
    bool set_size = false;
    bool set_keep = false;
    bool set_zoom = false;
    bool set_pos = false;
    bool set_corner = false;
    bool set_top = false;
    bool set_ghost = false;
    bool set_opacity = false;
    bool set_bg = false;
    bool set_fliph = false;
    bool set_flipv = false;
    bool set_rot = false;
    bool set_speed = false;
    bool set_loop = false;
    bool set_time = false;
    bool set_volume = false;
    bool set_brightness = false;
    bool set_darkness = false;
    bool set_contrast = false;
    bool set_saturation = false;
    bool set_hue = false;
    bool set_value_mul = false;
    bool set_sepia = false;
    bool set_invert = false;
    bool set_tint = false;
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
void apply_filters(RgbaFrame& frame, const AppOptions& opts);

void compute_target_size(int nat_w, int nat_h, const AppOptions& opts,
                         int& out_w, int& out_h);

MediaSource* open_media_source(const std::string& path, const AppOptions& opts,
                               std::string& err_msg);

bool compile_to_igxc(const std::string& input_path, const std::string& output_path,
                     const AppOptions& opts, std::string& err_msg);

bool is_igxc_data(const std::vector<unsigned char>& buf);

bool load_igxc_data(const std::vector<unsigned char>& buf,
                    const AppOptions& cli_overrides,
                    AppOptions& effective_opts,
                    std::vector<unsigned char>& payload_out,
                    std::string& source_ext_out,
                    std::string& xml_out,
                    std::string& err_msg);

int run_platform_app(const AppOptions& opts);
