#include "common.hpp"
#include "stb_image.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include <cstdio>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>

namespace {

// PNG-inspired 8-byte binary signature: 0x89 'I' 'G' 'X' 'C' '\r' '\n' 0x1A
const unsigned char IGXC_MAGIC[8] = {0x89, 'I', 'G', 'X', 'C', 0x0D, 0x0A, 0x1A};

void write_u32_be(std::vector<unsigned char>& buf, uint32_t v) {
    buf.push_back(static_cast<unsigned char>((v >> 24) & 0xFF));
    buf.push_back(static_cast<unsigned char>((v >> 16) & 0xFF));
    buf.push_back(static_cast<unsigned char>((v >> 8) & 0xFF));
    buf.push_back(static_cast<unsigned char>(v & 0xFF));
}

uint32_t read_u32_be(const unsigned char* p) {
    return (static_cast<uint32_t>(p[0]) << 24) |
           (static_cast<uint32_t>(p[1]) << 16) |
           (static_cast<uint32_t>(p[2]) << 8) |
           static_cast<uint32_t>(p[3]);
}

std::string xml_escape(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (char c : s) {
        if (c == '&') out += "&amp;";
        else if (c == '<') out += "&lt;";
        else if (c == '>') out += "&gt;";
        else if (c == '"') out += "&quot;";
        else out += c;
    }
    return out;
}

std::string xml_unescape(const std::string& s) {
    std::string out;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '&') {
            if (s.compare(i, 5, "&amp;") == 0) { out += '&'; i += 4; }
            else if (s.compare(i, 4, "&lt;") == 0) { out += '<'; i += 3; }
            else if (s.compare(i, 4, "&gt;") == 0) { out += '>'; i += 3; }
            else if (s.compare(i, 6, "&quot;") == 0) { out += '"'; i += 5; }
            else out += s[i];
        } else {
            out += s[i];
        }
    }
    return out;
}

bool get_xml_attr(const std::string& xml, const std::string& key, std::string& val) {
    std::string pat = " " + key + "=\"";
    size_t pos = xml.find(pat);
    if (pos == std::string::npos) return false;
    pos += pat.size();
    size_t end = xml.find('"', pos);
    if (end == std::string::npos) return false;
    val = xml_unescape(xml.substr(pos, end - pos));
    return true;
}

std::string format_hex(uint8_t r, uint8_t g, uint8_t b) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "#%02x%02x%02x", r, g, b);
    return buf;
}

bool parse_hex(const std::string& s, uint8_t& r, uint8_t& g, uint8_t& b) {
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

std::string build_xml(const std::string& src_name, const std::string& src_ext,
                      size_t raw_size, const AppOptions& o) {
    std::ostringstream ss;
    ss << std::fixed << std::setprecision(4);
    std::string bg_str = o.has_bg ? format_hex(o.bg_r, o.bg_g, o.bg_b) : "transparent";
    std::string tint_str = o.has_tint ? format_hex(o.tint_r, o.tint_g, o.tint_b) : "";

    ss << "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
       << "<igxc version=\"1\">\n"
       << "  <source name=\"" << xml_escape(src_name) << "\" ext=\"" << xml_escape(src_ext)
       << "\" bytes=\"" << raw_size << "\"/>\n"
       << "  <window w=\"" << o.req_w << "\" h=\"" << o.req_h
       << "\" has_size=\"" << (o.has_size ? 1 : 0) << "\" keep=\"" << (o.keep_aspect ? 1 : 0)
       << "\" ratio=\"" << (o.is_ratio ? 1 : 0) << "\" zoom=\"" << (o.allow_zoom ? 1 : 0)
       << "\" zoom_factor=\"" << o.zoom_factor << "\" pos_x=\"" << o.pos_x
       << "\" pos_y=\"" << o.pos_y << "\" has_pos=\"" << (o.has_pos ? 1 : 0)
       << "\" corner=\"" << xml_escape(o.corner) << "\" top=\"" << (o.always_on_top ? 1 : 0)
       << "\" ghost=\"" << (o.ghost ? 1 : 0) << "\" opacity=\"" << o.opacity
       << "\" bg=\"" << xml_escape(bg_str) << "\"/>\n"
       << "  <playback speed=\"" << o.speed << "\" loop=\"" << o.loop_limit
       << "\" time=\"" << o.max_seconds << "\" has_time=\"" << (o.has_time ? 1 : 0)
       << "\" volume=\"" << o.volume << "\"/>\n"
       << "  <transform fliph=\"" << (o.flip_h ? 1 : 0) << "\" flipv=\"" << (o.flip_v ? 1 : 0)
       << "\" rot=\"" << o.rotate_deg << "\"/>\n"
       << "  <filters brightness=\"" << o.brightness << "\" darkness=\"" << o.darkness
       << "\" contrast=\"" << o.contrast << "\" saturation=\"" << o.saturation
       << "\" hue=\"" << o.hue_deg << "\" val_mul=\"" << o.value_mul
       << "\" sepia=\"" << o.sepia << "\" invert=\"" << (o.invert ? 1 : 0)
       << "\" tint=\"" << tint_str << "\" tint_strength=\"" << o.tint_strength << "\"/>\n"
       << "</igxc>\n";
    return ss.str();
}

}  // namespace

bool is_igxc_data(const std::vector<unsigned char>& buf) {
    return buf.size() >= 21 && std::memcmp(buf.data(), IGXC_MAGIC, 8) == 0;
}

bool compile_to_igxc(const std::string& input_path, const std::string& output_path,
                     const AppOptions& opts, std::string& err_msg) {
    std::ifstream in(input_path, std::ios::binary | std::ios::ate);
    if (!in) {
        err_msg = "Cannot open input file '" + input_path + "'.";
        return false;
    }
    std::streamsize sz = in.tellg();
    if (sz <= 0) {
        err_msg = "Input file is empty.";
        return false;
    }
    in.seekg(0, std::ios::beg);
    std::vector<unsigned char> raw_payload(static_cast<size_t>(sz));
    if (!in.read(reinterpret_cast<char*>(raw_payload.data()), sz)) {
        err_msg = "Failed reading input file.";
        return false;
    }

    // Extract base filename and extension
    size_t slash = input_path.find_last_of("/\\");
    std::string base_name = (slash == std::string::npos) ? input_path : input_path.substr(slash + 1);
    size_t dot = base_name.find_last_of('.');
    std::string ext = (dot == std::string::npos) ? "" : base_name.substr(dot);

    std::string xml = build_xml(base_name, ext, raw_payload.size(), opts);

    int xml_comp_len = 0;
    unsigned char* xml_comp = stbi_zlib_compress(
        reinterpret_cast<unsigned char*>(const_cast<char*>(xml.data())),
        static_cast<int>(xml.size()), &xml_comp_len, 9);
    if (!xml_comp || xml_comp_len <= 0) {
        err_msg = "Failed to zlib-compress XML header.";
        if (xml_comp) std::free(xml_comp);
        return false;
    }

    // Compress payload with zlib and keep compressed version if smaller
    int pay_comp_len = 0;
    unsigned char* pay_comp = stbi_zlib_compress(
        raw_payload.data(), static_cast<int>(raw_payload.size()), &pay_comp_len, 8);
    bool use_comp_payload = (pay_comp != nullptr && pay_comp_len > 0 &&
                             static_cast<size_t>(pay_comp_len) < raw_payload.size());

    std::vector<unsigned char> out;
    out.reserve(32 + static_cast<size_t>(xml_comp_len) +
                (use_comp_payload ? static_cast<size_t>(pay_comp_len) : raw_payload.size()));

    out.insert(out.end(), IGXC_MAGIC, IGXC_MAGIC + 8);
    write_u32_be(out, static_cast<uint32_t>(xml_comp_len));
    write_u32_be(out, static_cast<uint32_t>(xml.size()));
    out.insert(out.end(), xml_comp, xml_comp + xml_comp_len);
    std::free(xml_comp);

    out.push_back(use_comp_payload ? 1 : 0);
    uint32_t stored_len = use_comp_payload ? static_cast<uint32_t>(pay_comp_len)
                                           : static_cast<uint32_t>(raw_payload.size());
    write_u32_be(out, stored_len);
    write_u32_be(out, static_cast<uint32_t>(raw_payload.size()));
    if (use_comp_payload) {
        out.insert(out.end(), pay_comp, pay_comp + pay_comp_len);
    } else {
        out.insert(out.end(), raw_payload.begin(), raw_payload.end());
    }
    if (pay_comp) std::free(pay_comp);

    std::ofstream fout(output_path, std::ios::binary);
    if (!fout) {
        err_msg = "Cannot write output file '" + output_path + "'.";
        return false;
    }
    fout.write(reinterpret_cast<const char*>(out.data()), static_cast<std::streamsize>(out.size()));
    if (!fout) {
        err_msg = "Write failed for '" + output_path + "'.";
        return false;
    }

    std::cout << "Compiled '" << output_path << "' (" << out.size() << " bytes, "
              << (use_comp_payload ? "zlib-compressed" : "packed") << ")\n";
    return true;
}

bool load_igxc_data(const std::vector<unsigned char>& buf,
                    const AppOptions& cli_overrides,
                    AppOptions& effective_opts,
                    std::vector<unsigned char>& payload_out,
                    std::string& source_ext_out,
                    std::string& xml_out,
                    std::string& err_msg) {
    if (!is_igxc_data(buf)) {
        err_msg = "Not a valid .igxc file.";
        return false;
    }

    size_t off = 8;
    uint32_t xml_comp_len = read_u32_be(buf.data() + off); off += 4;
    uint32_t xml_raw_len = read_u32_be(buf.data() + off); off += 4;
    (void)xml_raw_len;

    if (off + xml_comp_len + 9 > buf.size()) {
        err_msg = "Corrupt .igxc XML header.";
        return false;
    }

    int dec_xml_len = 0;
    char* dec_xml = stbi_zlib_decode_malloc(
        reinterpret_cast<const char*>(buf.data() + off),
        static_cast<int>(xml_comp_len), &dec_xml_len);
    if (!dec_xml || dec_xml_len <= 0) {
        if (dec_xml) std::free(dec_xml);
        err_msg = "Failed to decompress .igxc XML.";
        return false;
    }
    xml_out.assign(dec_xml, static_cast<size_t>(dec_xml_len));
    std::free(dec_xml);
    off += xml_comp_len;

    uint8_t comp_flag = buf[off++];
    uint32_t stored_len = read_u32_be(buf.data() + off); off += 4;
    uint32_t raw_len = read_u32_be(buf.data() + off); off += 4;
    (void)raw_len;

    if (off + stored_len > buf.size()) {
        err_msg = "Corrupt .igxc payload.";
        return false;
    }

    if (comp_flag == 1) {
        int dec_pay_len = 0;
        char* dec_pay = stbi_zlib_decode_malloc(
            reinterpret_cast<const char*>(buf.data() + off),
            static_cast<int>(stored_len), &dec_pay_len);
        if (!dec_pay || dec_pay_len <= 0) {
            if (dec_pay) std::free(dec_pay);
            err_msg = "Failed to decompress .igxc payload.";
            return false;
        }
        payload_out.assign(reinterpret_cast<unsigned char*>(dec_pay),
                           reinterpret_cast<unsigned char*>(dec_pay) + dec_pay_len);
        std::free(dec_pay);
    } else {
        payload_out.assign(buf.begin() + static_cast<std::ptrdiff_t>(off),
                           buf.begin() + static_cast<std::ptrdiff_t>(off + stored_len));
    }

    get_xml_attr(xml_out, "ext", source_ext_out);

    // Start from CLI defaults, load saved XML values, then re-apply any explicit CLI overrides
    effective_opts = cli_overrides;
    std::string v;
    auto gi = [&](const char* k, int& dst) {
        if (get_xml_attr(xml_out, k, v)) { try { dst = std::stoi(v); } catch (...) {} }
    };
    auto gb = [&](const char* k, bool& dst) {
        if (get_xml_attr(xml_out, k, v)) { dst = (v == "1" || v == "true"); }
    };
    auto gd = [&](const char* k, double& dst) {
        if (get_xml_attr(xml_out, k, v)) { try { dst = std::stod(v); } catch (...) {} }
    };
    auto gf = [&](const char* k, float& dst) {
        if (get_xml_attr(xml_out, k, v)) { try { dst = std::stof(v); } catch (...) {} }
    };

    if (!cli_overrides.set_size) {
        gi("w", effective_opts.req_w);
        gi("h", effective_opts.req_h);
        gb("has_size", effective_opts.has_size);
        gb("ratio", effective_opts.is_ratio);
    }
    if (!cli_overrides.set_keep) gb("keep", effective_opts.keep_aspect);
    if (!cli_overrides.set_zoom) {
        gb("zoom", effective_opts.allow_zoom);
        gd("zoom_factor", effective_opts.zoom_factor);
    }
    if (!cli_overrides.set_pos) {
        gi("pos_x", effective_opts.pos_x);
        gi("pos_y", effective_opts.pos_y);
        gb("has_pos", effective_opts.has_pos);
    }
    if (!cli_overrides.set_corner) get_xml_attr(xml_out, "corner", effective_opts.corner);
    if (!cli_overrides.set_top) gb("top", effective_opts.always_on_top);
    if (!cli_overrides.set_ghost) gb("ghost", effective_opts.ghost);
    if (!cli_overrides.set_opacity) gf("opacity", effective_opts.opacity);
    if (!cli_overrides.set_bg && get_xml_attr(xml_out, "bg", v)) {
        if (v == "transparent" || v == "none" || v.empty()) {
            effective_opts.has_bg = false;
            effective_opts.transparent_bg = true;
        } else if (parse_hex(v, effective_opts.bg_r, effective_opts.bg_g, effective_opts.bg_b)) {
            effective_opts.has_bg = true;
            effective_opts.transparent_bg = false;
        }
    }
    if (!cli_overrides.set_speed) gd("speed", effective_opts.speed);
    if (!cli_overrides.set_loop) gi("loop", effective_opts.loop_limit);
    if (!cli_overrides.set_time) {
        gd("time", effective_opts.max_seconds);
        gb("has_time", effective_opts.has_time);
    }
    if (!cli_overrides.set_volume) gi("volume", effective_opts.volume);
    if (!cli_overrides.set_fliph) gb("fliph", effective_opts.flip_h);
    if (!cli_overrides.set_flipv) gb("flipv", effective_opts.flip_v);
    if (!cli_overrides.set_rot) gi("rot", effective_opts.rotate_deg);

    if (!cli_overrides.set_brightness) gd("brightness", effective_opts.brightness);
    if (!cli_overrides.set_darkness) gd("darkness", effective_opts.darkness);
    if (!cli_overrides.set_contrast) gd("contrast", effective_opts.contrast);
    if (!cli_overrides.set_saturation) gd("saturation", effective_opts.saturation);
    if (!cli_overrides.set_hue) gd("hue", effective_opts.hue_deg);
    if (!cli_overrides.set_value_mul) gd("val_mul", effective_opts.value_mul);
    if (!cli_overrides.set_sepia) gd("sepia", effective_opts.sepia);
    if (!cli_overrides.set_invert) gb("invert", effective_opts.invert);
    if (!cli_overrides.set_tint && get_xml_attr(xml_out, "tint", v)) {
        if (!v.empty() && parse_hex(v, effective_opts.tint_r, effective_opts.tint_g, effective_opts.tint_b)) {
            effective_opts.has_tint = true;
        } else {
            effective_opts.has_tint = false;
        }
        gd("tint_strength", effective_opts.tint_strength);
    }

    return true;
}
