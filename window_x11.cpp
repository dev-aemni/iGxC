#ifndef _WIN32

#include "common.hpp"

#include <X11/Xatom.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/Xfixes.h>
#include <X11/extensions/shape.h>
#include <X11/keysym.h>
#include <poll.h>
#include <signal.h>
#include <sys/stat.h>

#include <iostream>
#include <memory>

namespace {

volatile sig_atomic_t g_stop = 0;
void on_sig(int) { g_stop = 1; }

struct MotifWmHints {
    unsigned long flags;
    unsigned long functions;
    unsigned long decorations;
    long input_mode;
    unsigned long status;
};

struct MaskInfo {
    int shift = 0;
    int bits = 0;
};

MaskInfo analyze_mask(unsigned long mask) {
    MaskInfo m;
    if (mask == 0) return m;
    while ((mask & 1UL) == 0) { mask >>= 1; m.shift++; }
    while (mask & 1UL) { mask >>= 1; m.bits++; }
    return m;
}

unsigned long pack_rgb(uint8_t r, uint8_t g, uint8_t b,
                       const MaskInfo& rm, const MaskInfo& gm, const MaskInfo& bm) {
    auto s = [](uint8_t c, int bits) -> unsigned long {
        if (bits <= 0) return 0;
        if (bits >= 8) return static_cast<unsigned long>(c) << (bits - 8);
        return static_cast<unsigned long>(c) >> (8 - bits);
    };
    return (s(r, rm.bits) << rm.shift) | (s(g, gm.bits) << gm.shift) | (s(b, bm.bits) << bm.shift);
}

bool wm_supports(Display* dpy, Window root, Atom target) {
    Atom sup = XInternAtom(dpy, "_NET_SUPPORTED", True);
    if (sup == None || target == None) return false;
    Atom type = None; int fmt = 0;
    unsigned long n = 0, after = 0;
    unsigned char* prop = nullptr;
    if (XGetWindowProperty(dpy, root, sup, 0, 1024, False, XA_ATOM,
                           &type, &fmt, &n, &after, &prop) != Success || !prop) return false;
    bool ok = false;
    if (type == XA_ATOM && fmt == 32) {
        Atom* atoms = reinterpret_cast<Atom*>(prop);
        for (unsigned long i = 0; i < n; ++i) {
            if (atoms[i] == target) { ok = true; break; }
        }
    }
    XFree(prop);
    return ok;
}

XImage* build_ximage(Display* dpy, Visual* vis, int depth,
                     const RgbaFrame& rf, const AppOptions& opts,
                     const MaskInfo& rm, const MaskInfo& gm, const MaskInfo& bm,
                     Pixmap* out_mask, bool& has_alpha_cutout) {
    int w = rf.width, h = rf.height;
    char* data = static_cast<char*>(std::malloc(static_cast<size_t>(w) * h * 4));
    if (!data) return nullptr;

    XImage* img = XCreateImage(dpy, vis, depth, ZPixmap, 0, data,
                               static_cast<unsigned int>(w), static_cast<unsigned int>(h), 32, 0);
    if (!img) { std::free(data); return nullptr; }

    has_alpha_cutout = false;
    if (opts.transparent_bg && !opts.has_bg) {
        for (size_t i = 3; i < rf.pixels.size(); i += 4) {
            if (rf.pixels[i] < 128) { has_alpha_cutout = true; break; }
        }
    }

    int bpr = (w + 7) / 8;
    std::vector<uint8_t> mask_bits;
    if (has_alpha_cutout) mask_bits.assign(static_cast<size_t>(bpr) * h, 0);

    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const uint8_t* p = rf.pixels.data() + (static_cast<size_t>(y) * w + x) * 4;
            uint8_t a = p[3];
            uint8_t r, g, b;
            if (has_alpha_cutout) {
                r = p[0]; g = p[1]; b = p[2];
                if (a >= 128) {
                    mask_bits[static_cast<size_t>(y) * bpr + (x / 8)] |= static_cast<uint8_t>(1 << (x % 8));
                }
            } else {
                uint8_t bg_r = opts.has_bg ? opts.bg_r : 0;
                uint8_t bg_g = opts.has_bg ? opts.bg_g : 0;
                uint8_t bg_b = opts.has_bg ? opts.bg_b : 0;
                r = static_cast<uint8_t>((p[0] * a + bg_r * (255 - a)) / 255);
                g = static_cast<uint8_t>((p[1] * a + bg_g * (255 - a)) / 255);
                b = static_cast<uint8_t>((p[2] * a + bg_b * (255 - a)) / 255);
            }
            XPutPixel(img, x, y, pack_rgb(r, g, b, rm, gm, bm));
        }
    }

    if (out_mask) {
        *out_mask = has_alpha_cutout
            ? XCreateBitmapFromData(dpy, DefaultRootWindow(dpy),
                                    reinterpret_cast<const char*>(mask_bits.data()),
                                    static_cast<unsigned int>(w), static_cast<unsigned int>(h))
            : None;
    }
    return img;
}

void lock_window_size(Display* dpy, Window win, int w, int h) {
    XSizeHints* sh = XAllocSizeHints();
    if (!sh) return;
    sh->flags = PSize | PMinSize | PMaxSize;
    sh->width = sh->min_width = sh->max_width = w;
    sh->height = sh->min_height = sh->max_height = h;
    XSetWMNormalHints(dpy, win, sh);
    XFree(sh);
}

time_t get_mtime(const std::string& path) {
    struct stat st{};
    return (stat(path.c_str(), &st) == 0) ? st.st_mtime : 0;
}

}  // namespace

int run_platform_app(const AppOptions& opts) {
    Display* dpy = XOpenDisplay(nullptr);
    if (!dpy) {
        std::cerr << "Error: cannot open X11 display (set DISPLAY=:0).\n";
        return 1;
    }

    signal(SIGINT, on_sig);
    signal(SIGTERM, on_sig);

    const int screen = DefaultScreen(dpy);
    const Window root = RootWindow(dpy, screen);
    Visual* vis = DefaultVisual(dpy, screen);
    const int depth = DefaultDepth(dpy, screen);
    const int scr_w = DisplayWidth(dpy, screen);
    const int scr_h = DisplayHeight(dpy, screen);

    const MaskInfo rm = analyze_mask(vis->red_mask);
    const MaskInfo gm = analyze_mask(vis->green_mask);
    const MaskInfo bm = analyze_mask(vis->blue_mask);

    size_t file_idx = 0;
    std::string err;
    std::unique_ptr<MediaSource> media(open_media_source(opts.files[file_idx], opts, err));
    if (!media) {
        std::cerr << "Error: " << err << "\n";
        XCloseDisplay(dpy);
        return 1;
    }

    int win_w = 0, win_h = 0;
    compute_target_size(media->natural_width(), media->natural_height(), opts, win_w, win_h);

    int init_x = 0, init_y = 0;
    if (opts.has_pos) {
        init_x = opts.pos_x;
        init_y = opts.pos_y;
    } else if (!opts.corner.empty()) {
        if (opts.corner == "tr") { init_x = std::max(0, scr_w - win_w); init_y = 0; }
        else if (opts.corner == "bl") { init_x = 0; init_y = std::max(0, scr_h - win_h); }
        else if (opts.corner == "br") { init_x = std::max(0, scr_w - win_w); init_y = std::max(0, scr_h - win_h); }
        else if (opts.corner == "center") { init_x = std::max(0, (scr_w - win_w) / 2); init_y = std::max(0, (scr_h - win_h) / 2); }
    }

    XSetWindowAttributes attrs{};
    attrs.background_pixel = BlackPixel(dpy, screen);
    attrs.event_mask = ExposureMask | KeyPressMask | ButtonPressMask |
                       ButtonReleaseMask | Button1MotionMask | StructureNotifyMask;

    Window win = XCreateWindow(dpy, root, init_x, init_y,
                               static_cast<unsigned int>(win_w),
                               static_cast<unsigned int>(win_h),
                               0, depth, InputOutput, vis,
                               CWBackPixel | CWEventMask, &attrs);
    XStoreName(dpy, win, "iGxC");
    lock_window_size(dpy, win, win_w, win_h);

    Atom motif_atom = XInternAtom(dpy, "_MOTIF_WM_HINTS", False);
    MotifWmHints mhints{2, 0, 0, 0, 0};
    XChangeProperty(dpy, win, motif_atom, motif_atom, 32, PropModeReplace,
                    reinterpret_cast<unsigned char*>(&mhints), 5);

    std::vector<Atom> states = {
        XInternAtom(dpy, "_NET_WM_STATE_SKIP_TASKBAR", False),
        XInternAtom(dpy, "_NET_WM_STATE_SKIP_PAGER", False)
    };
    if (opts.always_on_top) {
        states.push_back(XInternAtom(dpy, "_NET_WM_STATE_ABOVE", False));
    }
    Atom wm_state = XInternAtom(dpy, "_NET_WM_STATE", False);
    XChangeProperty(dpy, win, wm_state, XA_ATOM, 32, PropModeReplace,
                    reinterpret_cast<unsigned char*>(states.data()), static_cast<int>(states.size()));

    if (opts.opacity < 0.999f) {
        Atom op_atom = XInternAtom(dpy, "_NET_WM_WINDOW_OPACITY", False);
        unsigned long op_val = static_cast<unsigned long>(
            std::max(0.0f, std::min(1.0f, opts.opacity)) * 0xFFFFFFFFUL);
        XChangeProperty(dpy, win, op_atom, XA_CARDINAL, 32, PropModeReplace,
                        reinterpret_cast<unsigned char*>(&op_val), 1);
    }

    if (opts.ghost) {
        XserverRegion reg = XFixesCreateRegion(dpy, nullptr, 0);
        XFixesSetWindowShapeRegion(dpy, win, ShapeInput, 0, 0, reg);
        XFixesDestroyRegion(dpy, reg);
    }

    Atom net_moveresize = XInternAtom(dpy, "_NET_WM_MOVERESIZE", False);
    const bool use_wm_drag = wm_supports(dpy, root, net_moveresize);

    XMapWindow(dpy, win);
    if (opts.has_pos || !opts.corner.empty()) {
        XMoveWindow(dpy, win, init_x, init_y);
    }
    XFlush(dpy);

    GC gc = XCreateGC(dpy, win, 0, nullptr);

    struct CachedFrame {
        XImage* ximg = nullptr;
        Pixmap mask = None;
        bool cutout = false;
        int delay_ms = 100;
    };
    std::vector<CachedFrame> cache;
    XImage* live_vimg = nullptr;

    auto free_cache = [&]() {
        for (auto& cf : cache) {
            if (cf.ximg) XDestroyImage(cf.ximg);
            if (cf.mask != None) XFreePixmap(dpy, cf.mask);
        }
        cache.clear();
        if (live_vimg) { XDestroyImage(live_vimg); live_vimg = nullptr; }
    };

    auto rebuild_raster_cache = [&]() {
        free_cache();
        if (media->is_video()) return;
        int n = media->frame_count();
        cache.resize(static_cast<size_t>(n));
        for (int i = 0; i < n; ++i) {
            RgbaFrame rf;
            media->get_frame(i, win_w, win_h, rf);
            cache[static_cast<size_t>(i)].ximg = build_ximage(
                dpy, vis, depth, rf, opts, rm, gm, bm,
                &cache[static_cast<size_t>(i)].mask,
                cache[static_cast<size_t>(i)].cutout);
            cache[static_cast<size_t>(i)].delay_ms =
                std::max(10, static_cast<int>(rf.delay_ms / opts.speed));
        }
    };

    rebuild_raster_cache();

    using clock = std::chrono::steady_clock;
    const auto app_start = clock::now();
    const auto app_end = app_start + std::chrono::duration_cast<clock::duration>(
                                         std::chrono::duration<double>(opts.max_seconds));
    auto item_start = app_start;
    auto next_frame_at = app_start;
    auto next_watch_at = app_start + std::chrono::milliseconds(500);
    time_t last_mtime = get_mtime(opts.files[file_idx]);

    int cur_idx = 0;
    int loops_done = 0;
    bool paused = false;
    bool need_redraw = true;
    bool running = true;
    bool dragging = false;
    int drag_rx = 0, drag_ry = 0, drag_wx = 0, drag_wy = 0;

    auto apply_resize = [&](double factor) {
        int nw = std::max(16, static_cast<int>(std::round(win_w * factor)));
        int nh = std::max(16, static_cast<int>(std::round(win_h * factor)));
        if (nw == win_w && nh == win_h) return;
        win_w = nw; win_h = nh;
        lock_window_size(dpy, win, win_w, win_h);
        XResizeWindow(dpy, win, static_cast<unsigned int>(win_w), static_cast<unsigned int>(win_h));
        if (!media->is_video()) rebuild_raster_cache();
        need_redraw = true;
    };

    auto switch_file = [&](size_t next_idx) {
        std::string nerr;
        std::unique_ptr<MediaSource> nm(open_media_source(opts.files[next_idx], opts, nerr));
        if (!nm) return false;
        file_idx = next_idx;
        media = std::move(nm);
        compute_target_size(media->natural_width(), media->natural_height(), opts, win_w, win_h);
        lock_window_size(dpy, win, win_w, win_h);
        XResizeWindow(dpy, win, static_cast<unsigned int>(win_w), static_cast<unsigned int>(win_h));
        rebuild_raster_cache();
        cur_idx = 0;
        loops_done = 0;
        item_start = clock::now();
        next_frame_at = item_start;
        last_mtime = get_mtime(opts.files[file_idx]);
        need_redraw = true;
        return true;
    };

    if (!media->is_video() && !cache.empty()) {
        next_frame_at = app_start + std::chrono::milliseconds(cache[0].delay_ms);
    }

    const int x11_fd = ConnectionNumber(dpy);
    while (running && !g_stop) {
        while (XPending(dpy) > 0) {
            XEvent ev;
            XNextEvent(dpy, &ev);
            if (ev.type == Expose && ev.xexpose.count == 0) {
                need_redraw = true;
            } else if (ev.type == ButtonPress) {
                if (ev.xbutton.button == Button1 && !opts.ghost) {
                    XSetInputFocus(dpy, win, RevertToPointerRoot, CurrentTime);
                    if (use_wm_drag) {
                        XUngrabPointer(dpy, CurrentTime);
                        XEvent msg{};
                        msg.xclient.type = ClientMessage;
                        msg.xclient.window = win;
                        msg.xclient.message_type = net_moveresize;
                        msg.xclient.format = 32;
                        msg.xclient.data.l[0] = ev.xbutton.x_root;
                        msg.xclient.data.l[1] = ev.xbutton.y_root;
                        msg.xclient.data.l[2] = 8;
                        msg.xclient.data.l[3] = Button1;
                        msg.xclient.data.l[4] = 1;
                        XSendEvent(dpy, root, False,
                                   SubstructureRedirectMask | SubstructureNotifyMask, &msg);
                        XFlush(dpy);
                    } else {
                        Window ch = None;
                        XTranslateCoordinates(dpy, win, root, 0, 0, &drag_wx, &drag_wy, &ch);
                        dragging = true;
                        drag_rx = ev.xbutton.x_root;
                        drag_ry = ev.xbutton.y_root;
                    }
                } else if (ev.xbutton.button == Button4) {
                    if (opts.allow_zoom) apply_resize(1.1);
                } else if (ev.xbutton.button == Button5) {
                    if (opts.allow_zoom) apply_resize(0.9);
                }
            } else if (ev.type == MotionNotify && dragging) {
                XEvent latest = ev;
                while (XCheckTypedWindowEvent(dpy, win, MotionNotify, &latest)) {}
                XMoveWindow(dpy, win,
                            drag_wx + (latest.xmotion.x_root - drag_rx),
                            drag_wy + (latest.xmotion.y_root - drag_ry));
                XFlush(dpy);
            } else if (ev.type == ButtonRelease && ev.xbutton.button == Button1) {
                dragging = false;
            } else if (ev.type == KeyPress) {
                KeySym ks = XLookupKeysym(&ev.xkey, 0);
                if ((ev.xkey.state & ControlMask) && (ks == XK_c || ks == XK_C)) {
                    running = false;
                } else if (ks == XK_space) {
                    paused = !paused;
                    media->set_paused(paused);
                    next_frame_at = clock::now();
                } else if (ks == XK_Right && !media->is_video() && cache.size() > 1) {
                    cur_idx = (cur_idx + 1) % static_cast<int>(cache.size());
                    need_redraw = true;
                } else if (ks == XK_Left && !media->is_video() && cache.size() > 1) {
                    cur_idx = (cur_idx - 1 + static_cast<int>(cache.size())) % static_cast<int>(cache.size());
                    need_redraw = true;
                } else if (ks == XK_plus || ks == XK_equal || ks == XK_KP_Add) {
                    if (opts.allow_zoom) apply_resize(1.1);
                } else if (ks == XK_minus || ks == XK_KP_Subtract) {
                    if (opts.allow_zoom) apply_resize(0.9);
                }
            }
        }
        if (!running || g_stop) break;

        auto now = clock::now();
        if (opts.has_time && now >= app_end) break;

        if (opts.watch && now >= next_watch_at) {
            next_watch_at = now + std::chrono::milliseconds(500);
            time_t mt = get_mtime(opts.files[file_idx]);
            if (mt != 0 && mt != last_mtime) {
                switch_file(file_idx);
            }
        }

        if (opts.files.size() > 1 && opts.has_each) {
            double item_elapsed = std::chrono::duration<double>(now - item_start).count();
            if (item_elapsed >= opts.each_seconds) {
                switch_file((file_idx + 1) % opts.files.size());
            }
        }

        if (media->is_video()) {
            RgbaFrame vf;
            bool got_new = false, looped = false;
            if (!media->step_video_next(win_w, win_h, opts.speed, paused, vf, got_new, looped)) {
                break;
            }
            if (looped) {
                loops_done++;
                if (opts.loop_limit > 0 && loops_done >= opts.loop_limit) {
                    if (opts.files.size() > 1 && !opts.has_each) {
                        switch_file((file_idx + 1) % opts.files.size());
                    } else {
                        break;
                    }
                }
            }
            if (got_new) {
                if (live_vimg) XDestroyImage(live_vimg);
                bool dummy = false;
                live_vimg = build_ximage(dpy, vis, depth, vf, opts, rm, gm, bm, nullptr, dummy);
                need_redraw = true;
            }
            if (need_redraw && live_vimg) {
                XPutImage(dpy, win, gc, live_vimg, 0, 0, 0, 0,
                          static_cast<unsigned int>(win_w), static_cast<unsigned int>(win_h));
                XFlush(dpy);
                need_redraw = false;
            }
        } else {
            if (!paused && cache.size() > 1 && now >= next_frame_at) {
                int next_i = cur_idx + 1;
                if (next_i >= static_cast<int>(cache.size())) {
                    next_i = 0;
                    loops_done++;
                    if (opts.loop_limit > 0 && loops_done >= opts.loop_limit) {
                        if (opts.files.size() > 1 && !opts.has_each) {
                            switch_file((file_idx + 1) % opts.files.size());
                            continue;
                        } else {
                            break;
                        }
                    }
                }
                cur_idx = next_i;
                next_frame_at = now + std::chrono::milliseconds(cache[static_cast<size_t>(cur_idx)].delay_ms);
                need_redraw = true;
            }

            if (need_redraw && !cache.empty()) {
                auto& cf = cache[static_cast<size_t>(cur_idx)];
                if (cf.cutout && cf.mask != None) {
                    XShapeCombineMask(dpy, win, ShapeBounding, 0, 0, cf.mask, ShapeSet);
                } else {
                    XShapeCombineMask(dpy, win, ShapeBounding, 0, 0, None, ShapeSet);
                }
                if (cf.ximg) {
                    XPutImage(dpy, win, gc, cf.ximg, 0, 0, 0, 0,
                              static_cast<unsigned int>(win_w), static_cast<unsigned int>(win_h));
                }
                XFlush(dpy);
                need_redraw = false;
            }
        }

        int timeout_ms = media->is_video() ? (paused ? 50 : 5) : 50;
        if (!media->is_video() && !paused && cache.size() > 1) {
            auto diff = std::chrono::duration_cast<std::chrono::milliseconds>(next_frame_at - now).count();
            timeout_ms = static_cast<int>(std::max<long long>(1, std::min<long long>(diff, 50)));
        }
        if (opts.has_time) {
            auto rem = std::chrono::duration_cast<std::chrono::milliseconds>(app_end - now).count();
            timeout_ms = std::min(timeout_ms, static_cast<int>(std::max<long long>(1, rem)));
        }

        struct pollfd pfd{x11_fd, POLLIN, 0};
        poll(&pfd, 1, timeout_ms);
    }

    free_cache();
    XFreeGC(dpy, gc);
    XDestroyWindow(dpy, win);
    XCloseDisplay(dpy);
    return 0;
}

#endif
