#include "common.hpp"
#include <sys/stat.h>
#include <cctype>
#include <fstream>
#include <iostream>
#include <string>

namespace {

bool parse_pair(const std::string& s, int& a, int& b, bool allow_zero) {
    size_t pos = s.find_first_of("xX");
    if (pos == std::string::npos) return false;
    try {
        std::string sa = s.substr(0, pos);
        std::string sb = s.substr(pos + 1);
        a = sa.empty() ? 0 : std::stoi(sa);
        b = sb.empty() ? 0 : std::stoi(sb);
    } catch (...) {
        return false;
    }
    if (allow_zero) return (a >= 0 && b >= 0 && (a > 0 || b > 0));
    return true;
}

bool parse_size_arg(const std::string& s, int& w, int& h, bool& is_ratio) {
    size_t colon = s.find(':');
    if (colon != std::string::npos) {
        try {
            w = std::stoi(s.substr(0, colon));
            h = std::stoi(s.substr(colon + 1));
        } catch (...) {
            return false;
        }
        is_ratio = true;
        return (w > 0 && h > 0);
    }
    is_ratio = false;
    return parse_pair(s, w, h, true);
}

bool parse_hex_color(const std::string& s, uint8_t& r, uint8_t& g, uint8_t& b) {
    std::string h = (!s.empty() && s[0] == '#') ? s.substr(1) : s;
    if (h.size() != 6) return false;
    try {
        unsigned long v = std::stoul(h, nullptr, 16);
        r = static_cast<uint8_t>((v >> 16) & 0xFF);
        g = static_cast<uint8_t>((v >> 8) & 0xFF);
        b = static_cast<uint8_t>(v & 0xFF);
        return true;
    } catch (...) {
        return false;
    }
}

bool parse_tint_arg(const std::string& s, uint8_t& r, uint8_t& g, uint8_t& b, double& strength) {
    size_t colon = s.find(':');
    std::string hex = (colon == std::string::npos) ? s : s.substr(0, colon);
    if (!parse_hex_color(hex, r, g, b)) return false;
    if (colon != std::string::npos) {
        try {
            strength = std::max(0.0, std::min(1.0, std::stod(s.substr(colon + 1))));
        } catch (...) {
            return false;
        }
    }
    return true;
}

bool parse_hsv_arg(const std::string& s, double& h, double& sat, double& val) {
    size_t c1 = s.find(',');
    size_t c2 = (c1 == std::string::npos) ? std::string::npos : s.find(',', c1 + 1);
    if (c1 == std::string::npos || c2 == std::string::npos) return false;
    try {
        h = std::stod(s.substr(0, c1));
        sat = std::max(0.0, std::stod(s.substr(c1 + 1, c2 - c1 - 1)));
        val = std::max(0.0, std::stod(s.substr(c2 + 1)));
    } catch (...) {
        return false;
    }
    return true;
}

void print_usage(const char* prog) {
    std::cerr
        << "Usage:\n  " << prog << " <file1> [file2 ...] [options]\n\n"
        << "Supported: .igxc, GIF, MP4/MKV/WEBM/MOV, SVG, PNG, JPG/JPE/JPEG, BMP, PPM/PGM/PBM, TGA, WEBP\n\n"
        << "Compile & Inspect:\n"
        << "  -o / -compile OUT.igxc  Compile media + options into compressed .igxc format\n"
        << "  -info                   Print embedded XML metadata of a .igxc file\n\n"
        << "Window & Playback:\n"
        << "  -size WxH|W:H   Resize (e.g. 250x400, 250x0, or ratio 9:16)\n"
        << "  -keep           Keep aspect ratio within -size WxH\n"
        << "  -zoom [true|false|N] Enable +/- & wheel zoom (OFF by default; optional scale N)\n"
        << "  -pos XxY        Start window at X,Y\n"
        << "  -corner POS     Snap to tl, tr, bl, br, or center\n"
        << "  -top            Always on top\n"
        << "  -opacity 0..1   Window opacity (default 1.0)\n"
        << "  -ghost          Click-through mode\n"
        << "  -bg #RRGGBB     Solid background color (or 'transparent')\n"
        << "  -fliph / -flipv Flip horizontally / vertically\n"
        << "  -rot DEG        Rotate 0, 90, 180, or 270\n"
        << "  -speed MULT     Playback speed (e.g. 1.5, 0.5)\n"
        << "  -loop N         Close after N loops (0 = infinite)\n"
        << "  -time SEC       Auto-close after SEC seconds\n"
        << "  -each SEC       Switch playlist files every SEC seconds\n"
        << "  -watch          Auto-reload when file changes on disk\n"
        << "  -volume 0..100  Video audio volume (default 0 = off)\n\n"
        << "Filter Effects:\n"
        << "  -brightness VAL Brightness shift (-1.0..1.0, default 0)\n"
        << "  -darkness VAL   Darken factor (0.0..1.0, default 0)\n"
        << "  -contrast VAL   Contrast multiplier (default 1.0)\n"
        << "  -saturation VAL Saturation multiplier (default 1.0)\n"
        << "  -hue DEG        Hue shift in degrees (-360..360)\n"
        << "  -hsv H,S,V      Combined hue(deg), saturation(mul), value(mul)\n"
        << "  -tint #HEX[:S]  Color tint (#RRGGBB, optional strength 0..1)\n"
        << "  -sepia 0..1     Sepia tone amount\n"
        << "  -invert         Invert colors\n"
        << "  -grayscale      Shortcut for -saturation 0\n\n"
        << "Controls (click window first):\n"
        << "  Drag: move | Space: pause | Left/Right: step | +/- or Wheel (with -zoom): zoom | Ctrl+C: close\n";
}

}  // namespace

int main(int argc, char* argv[]) {
    AppOptions opts;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        auto need = [&](const char* flag) -> bool {
            if (i + 1 >= argc) {
                std::cerr << "Error: missing value for " << flag << "\n";
                return false;
            }
            return true;
        };

        if (arg == "-h" || arg == "--help") {
            print_usage(argv[0]);
            return 0;
        } else if (arg == "-o" || arg == "-compile" || arg == "-out") {
            if (!need(arg.c_str())) return 1;
            opts.compile_out = argv[++i];
            if (opts.compile_out.size() < 5 ||
                opts.compile_out.substr(opts.compile_out.size() - 5) != ".igxc") {
                opts.compile_out += ".igxc";
            }
        } else if (arg == "-info") {
            opts.inspect_igxc = true;
        } else if (arg == "-size") {
            if (!need("-size") || !parse_size_arg(argv[++i], opts.req_w, opts.req_h, opts.is_ratio)) {
                std::cerr << "Error: invalid -size (expected WxH, 250x0, or ratio 9:16).\n";
                return 1;
            }
            opts.has_size = true;
            opts.set_size = true;
        } else if (arg == "-keep") {
            opts.keep_aspect = true;
            opts.set_keep = true;
        } else if (arg == "-zoom") {
            opts.allow_zoom = true;
            opts.set_zoom = true;
            if (i + 1 < argc) {
                std::string v = argv[i + 1];
                std::string low = v;
                for (char& c : low) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
                if (low == "true" || low == "on" || low == "yes") {
                    opts.allow_zoom = true;
                    ++i;
                } else if (low == "false" || low == "off" || low == "no" || low == "0") {
                    opts.allow_zoom = false;
                    ++i;
                } else {
                    struct stat st{};
                    if (stat(v.c_str(), &st) != 0) {
                        try {
                            size_t idx = 0;
                            double z = std::stod(v, &idx);
                            if (idx == v.size() && z > 0.0) {
                                opts.zoom_factor = z;
                                ++i;
                            }
                        } catch (...) {}
                    }
                }
            }
        } else if (arg == "-pos") {
            if (!need("-pos") || !parse_pair(argv[++i], opts.pos_x, opts.pos_y, false)) {
                std::cerr << "Error: invalid -pos (expected XxY).\n";
                return 1;
            }
            opts.has_pos = true;
            opts.set_pos = true;
        } else if (arg == "-corner") {
            if (!need("-corner")) return 1;
            opts.corner = argv[++i];
            opts.set_corner = true;
        } else if (arg == "-top") {
            opts.always_on_top = true;
            opts.set_top = true;
        } else if (arg == "-ghost") {
            opts.ghost = true;
            opts.set_ghost = true;
        } else if (arg == "-opacity") {
            if (!need("-opacity")) return 1;
            opts.opacity = std::stof(argv[++i]);
            opts.set_opacity = true;
        } else if (arg == "-bg") {
            if (!need("-bg")) return 1;
            std::string val = argv[++i];
            if (val == "transparent" || val == "none") {
                opts.has_bg = false;
                opts.transparent_bg = true;
            } else if (parse_hex_color(val, opts.bg_r, opts.bg_g, opts.bg_b)) {
                opts.has_bg = true;
                opts.transparent_bg = false;
            } else {
                std::cerr << "Error: invalid -bg (use #RRGGBB or transparent).\n";
                return 1;
            }
            opts.set_bg = true;
        } else if (arg == "-fliph") {
            opts.flip_h = true;
            opts.set_fliph = true;
        } else if (arg == "-flipv") {
            opts.flip_v = true;
            opts.set_flipv = true;
        } else if (arg == "-rot") {
            if (!need("-rot")) return 1;
            opts.rotate_deg = std::stoi(argv[++i]);
            opts.set_rot = true;
        } else if (arg == "-speed") {
            if (!need("-speed")) return 1;
            opts.speed = std::max(0.05, std::stod(argv[++i]));
            opts.set_speed = true;
        } else if (arg == "-loop") {
            if (!need("-loop")) return 1;
            opts.loop_limit = std::max(0, std::stoi(argv[++i]));
            opts.set_loop = true;
        } else if (arg == "-time") {
            if (!need("-time")) return 1;
            opts.max_seconds = std::stod(argv[++i]);
            if (opts.max_seconds <= 0.0) {
                std::cerr << "Error: -time must be > 0.\n";
                return 1;
            }
            opts.has_time = true;
            opts.set_time = true;
        } else if (arg == "-each") {
            if (!need("-each")) return 1;
            opts.each_seconds = std::stod(argv[++i]);
            if (opts.each_seconds <= 0.0) {
                std::cerr << "Error: -each must be > 0.\n";
                return 1;
            }
            opts.has_each = true;
        } else if (arg == "-watch") {
            opts.watch = true;
        } else if (arg == "-volume") {
            if (!need("-volume")) return 1;
            opts.volume = std::max(0, std::min(100, std::stoi(argv[++i])));
            opts.set_volume = true;
        } else if (arg == "-brightness") {
            if (!need("-brightness")) return 1;
            opts.brightness = std::stod(argv[++i]);
            opts.set_brightness = true;
        } else if (arg == "-darkness") {
            if (!need("-darkness")) return 1;
            opts.darkness = std::max(0.0, std::min(1.0, std::stod(argv[++i])));
            opts.set_darkness = true;
        } else if (arg == "-contrast") {
            if (!need("-contrast")) return 1;
            opts.contrast = std::max(0.0, std::stod(argv[++i]));
            opts.set_contrast = true;
        } else if (arg == "-saturation") {
            if (!need("-saturation")) return 1;
            opts.saturation = std::max(0.0, std::stod(argv[++i]));
            opts.set_saturation = true;
        } else if (arg == "-grayscale") {
            opts.saturation = 0.0;
            opts.set_saturation = true;
        } else if (arg == "-hue") {
            if (!need("-hue")) return 1;
            opts.hue_deg = std::stod(argv[++i]);
            opts.set_hue = true;
        } else if (arg == "-hsv") {
            if (!need("-hsv") || !parse_hsv_arg(argv[++i], opts.hue_deg, opts.saturation, opts.value_mul)) {
                std::cerr << "Error: invalid -hsv (expected H,S,V e.g. 30,1.2,0.9).\n";
                return 1;
            }
            opts.set_hue = true;
            opts.set_saturation = true;
            opts.set_value_mul = true;
        } else if (arg == "-tint") {
            if (!need("-tint") || !parse_tint_arg(argv[++i], opts.tint_r, opts.tint_g, opts.tint_b, opts.tint_strength)) {
                std::cerr << "Error: invalid -tint (expected #RRGGBB or #RRGGBB:strength).\n";
                return 1;
            }
            opts.has_tint = true;
            opts.set_tint = true;
        } else if (arg == "-sepia") {
            if (!need("-sepia")) return 1;
            opts.sepia = std::max(0.0, std::min(1.0, std::stod(argv[++i])));
            opts.set_sepia = true;
        } else if (arg == "-invert") {
            opts.invert = true;
            opts.set_invert = true;
        } else if (!arg.empty() && arg[0] == '-') {
            std::cerr << "Error: unknown option: " << arg << "\n";
            return 1;
        } else {
            opts.files.push_back(arg);
        }
    }

    if (opts.files.empty()) {
        print_usage(argv[0]);
        return 1;
    }

    if (opts.inspect_igxc) {
        std::ifstream f(opts.files[0], std::ios::binary | std::ios::ate);
        if (!f) { std::cerr << "Error: cannot open '" << opts.files[0] << "'.\n"; return 1; }
        std::streamsize sz = f.tellg();
        f.seekg(0, std::ios::beg);
        std::vector<unsigned char> buf(static_cast<size_t>(sz));
        f.read(reinterpret_cast<char*>(buf.data()), sz);
        AppOptions eff;
        std::vector<unsigned char> pay;
        std::string ext, xml, err;
        if (!load_igxc_data(buf, opts, eff, pay, ext, xml, err)) {
            std::cerr << "Error: " << err << "\n";
            return 1;
        }
        std::cout << xml;
        return 0;
    }

    if (!opts.compile_out.empty()) {
        std::string err;
        if (!compile_to_igxc(opts.files[0], opts.compile_out, opts, err)) {
            std::cerr << "Error: " << err << "\n";
            return 1;
        }
        return 0;
    }

    return run_platform_app(opts);
}
