#ifdef _WIN32

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "common.hpp"

#include <fstream>
#include <iostream>
#include <memory>

namespace {

struct WinState {
    AppOptions opts;
    std::unique_ptr<MediaSource> media;
    size_t file_idx = 0;
    int win_w = 0;
    int win_h = 0;
    std::vector<std::vector<uint8_t>> frames_bgra;
    std::vector<int> delays_ms;
    int cur_idx = 0;
    int loops_done = 0;
    bool paused = false;
    BITMAPINFO bmi{};
};

HWND g_hwnd = nullptr;

BOOL WINAPI ctrl_handler(DWORD t) {
    if ((t == CTRL_C_EVENT || t == CTRL_CLOSE_EVENT || t == CTRL_BREAK_EVENT) && g_hwnd) {
        PostMessageA(g_hwnd, WM_CLOSE, 0, 0);
        return TRUE;
    }
    return FALSE;
}

AppOptions resolve_effective_opts(const std::string& path, const AppOptions& base) {
    std::ifstream f(path, std::ios::binary | std::ios::ate);
    if (!f) return base;
    std::streamsize sz = f.tellg();
    if (sz < 21) return base;
    f.seekg(0, std::ios::beg);
    std::vector<unsigned char> buf(static_cast<size_t>(sz));
    if (!f.read(reinterpret_cast<char*>(buf.data()), sz)) return base;
    if (!is_igxc_data(buf)) return base;

    AppOptions eff = base;
    std::vector<unsigned char> p;
    std::string ext, xml, err;
    if (load_igxc_data(buf, base, eff, p, ext, xml, err)) return eff;
    return base;
}

void build_win_frames(WinState& st) {
    int n = st.media->frame_count();
    st.frames_bgra.resize(static_cast<size_t>(n));
    st.delays_ms.resize(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        RgbaFrame rf;
        st.media->get_frame(i, st.win_w, st.win_h, rf);
        auto& bgra = st.frames_bgra[static_cast<size_t>(i)];
        bgra.resize(static_cast<size_t>(st.win_w) * st.win_h * 4);
        for (size_t p = 0; p < bgra.size(); p += 4) {
            uint8_t a = rf.pixels[p + 3];
            if (st.opts.transparent_bg && !st.opts.has_bg) {
                bgra[p + 0] = static_cast<uint8_t>((rf.pixels[p + 2] * a) / 255);
                bgra[p + 1] = static_cast<uint8_t>((rf.pixels[p + 1] * a) / 255);
                bgra[p + 2] = static_cast<uint8_t>((rf.pixels[p + 0] * a) / 255);
                bgra[p + 3] = a;
            } else {
                uint8_t br = st.opts.has_bg ? st.opts.bg_r : 0;
                uint8_t bg = st.opts.has_bg ? st.opts.bg_g : 0;
                uint8_t bb = st.opts.has_bg ? st.opts.bg_b : 0;
                bgra[p + 0] = static_cast<uint8_t>((rf.pixels[p + 2] * a + bb * (255 - a)) / 255);
                bgra[p + 1] = static_cast<uint8_t>((rf.pixels[p + 1] * a + bg * (255 - a)) / 255);
                bgra[p + 2] = static_cast<uint8_t>((rf.pixels[p + 0] * a + br * (255 - a)) / 255);
                bgra[p + 3] = 255;
            }
        }
        st.delays_ms[static_cast<size_t>(i)] = std::max(10, static_cast<int>(rf.delay_ms / st.opts.speed));
    }
    st.bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    st.bmi.bmiHeader.biWidth = st.win_w;
    st.bmi.bmiHeader.biHeight = -st.win_h;
    st.bmi.bmiHeader.biPlanes = 1;
    st.bmi.bmiHeader.biBitCount = 32;
    st.bmi.bmiHeader.biCompression = BI_RGB;
}

void render_win(HWND hwnd, WinState& st) {
    if (st.frames_bgra.empty()) return;
    HDC hdc_screen = GetDC(nullptr);
    HDC hdc_mem = CreateCompatibleDC(hdc_screen);
    void* bits = nullptr;
    HBITMAP hbmp = CreateDIBSection(hdc_screen, &st.bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    std::memcpy(bits, st.frames_bgra[static_cast<size_t>(st.cur_idx)].data(),
                static_cast<size_t>(st.win_w) * st.win_h * 4);
    HGDIOBJ old = SelectObject(hdc_mem, hbmp);

    SIZE sz{st.win_w, st.win_h};
    POINT src{0, 0};
    BLENDFUNCTION bf{AC_SRC_OVER, 0,
                     static_cast<BYTE>(std::max(0.0f, std::min(1.0f, st.opts.opacity)) * 255.0f),
                     AC_SRC_ALPHA};
    UpdateLayeredWindow(hwnd, hdc_screen, nullptr, &sz, hdc_mem, &src, 0, &bf, ULW_ALPHA);

    SelectObject(hdc_mem, old);
    DeleteObject(hbmp);
    DeleteDC(hdc_mem);
    ReleaseDC(nullptr, hdc_screen);
}

LRESULT CALLBACK wnd_proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp) {
    auto* st = reinterpret_cast<WinState*>(GetWindowLongPtrA(hwnd, GWLP_USERDATA));
    switch (msg) {
        case WM_NCCREATE: {
            auto* cs = reinterpret_cast<CREATESTRUCTA*>(lp);
            SetWindowLongPtrA(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(cs->lpCreateParams));
            return TRUE;
        }
        case WM_NCHITTEST:
            return (st && st->opts.ghost) ? HTTRANSPARENT : HTCAPTION;
        case WM_KEYDOWN:
            if (wp == 'C' && (GetKeyState(VK_CONTROL) & 0x8000)) { DestroyWindow(hwnd); return 0; }
            if (st && wp == VK_SPACE) { st->paused = !st->paused; return 0; }
            break;
        case WM_MOUSEWHEEL:
            if (st && st->opts.allow_zoom) {
                int delta = GET_WHEEL_DELTA_WPARAM(wp);
                double f = (delta > 0) ? 1.1 : 0.9;
                st->win_w = std::max(16, static_cast<int>(st->win_w * f));
                st->win_h = std::max(16, static_cast<int>(st->win_h * f));
                build_win_frames(*st);
                render_win(hwnd, *st);
            }
            return 0;
        case WM_TIMER:
            if (!st) break;
            if (wp == 1 && !st->paused && st->frames_bgra.size() > 1) {
                st->cur_idx = (st->cur_idx + 1) % static_cast<int>(st->frames_bgra.size());
                if (st->cur_idx == 0 && st->opts.loop_limit > 0 && ++st->loops_done >= st->opts.loop_limit) {
                    DestroyWindow(hwnd);
                    return 0;
                }
                SetTimer(hwnd, 1, static_cast<UINT>(st->delays_ms[static_cast<size_t>(st->cur_idx)]), nullptr);
                render_win(hwnd, *st);
            } else if (wp == 2) {
                DestroyWindow(hwnd);
            }
            return 0;
        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;
    }
    return DefWindowProcA(hwnd, msg, wp, lp);
}

}  // namespace

int run_platform_app(const AppOptions& cli_opts) {
    WinState st;
    st.opts = resolve_effective_opts(cli_opts.files[0], cli_opts);
    std::string err;
    st.media.reset(open_media_source(cli_opts.files[0], st.opts, err));
    if (!st.media) { std::cerr << "Error: " << err << "\n"; return 1; }
    compute_target_size(st.media->natural_width(), st.media->natural_height(), st.opts, st.win_w, st.win_h);
    build_win_frames(st);

    int x = st.opts.has_pos ? st.opts.pos_x : 100;
    int y = st.opts.has_pos ? st.opts.pos_y : 100;
    int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
    if (!st.opts.has_pos && !st.opts.corner.empty()) {
        if (st.opts.corner == "tr") { x = sw - st.win_w; y = 0; }
        else if (st.opts.corner == "bl") { x = 0; y = sh - st.win_h; }
        else if (st.opts.corner == "br") { x = sw - st.win_w; y = sh - st.win_h; }
        else if (st.opts.corner == "center") { x = (sw - st.win_w) / 2; y = (sh - st.win_h) / 2; }
    }

    HINSTANCE hi = GetModuleHandleA(nullptr);
    WNDCLASSA wc{};
    wc.lpfnWndProc = wnd_proc;
    wc.hInstance = hi;
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wc.lpszClassName = "iGxCClass";
    RegisterClassA(&wc);

    DWORD ex = WS_EX_TOOLWINDOW | WS_EX_LAYERED;
    if (st.opts.always_on_top) ex |= WS_EX_TOPMOST;
    if (st.opts.ghost) ex |= WS_EX_TRANSPARENT;

    HWND hwnd = CreateWindowExA(ex, wc.lpszClassName, "iGxC", WS_POPUP | WS_VISIBLE,
                                x, y, st.win_w, st.win_h, nullptr, nullptr, hi, &st);
    if (!hwnd) return 1;
    g_hwnd = hwnd;
    SetConsoleCtrlHandler(ctrl_handler, TRUE);
    render_win(hwnd, st);

    if (st.frames_bgra.size() > 1) SetTimer(hwnd, 1, static_cast<UINT>(st.delays_ms[0]), nullptr);
    if (st.opts.has_time) SetTimer(hwnd, 2, static_cast<UINT>(std::max(1.0, st.opts.max_seconds * 1000.0)), nullptr);

    MSG msg;
    while (GetMessageA(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageA(&msg);
    }
    return 0;
}

#endif
