#include "common.hpp"

#define SDL_MAIN_HANDLED
#ifdef IGXC_USE_SDL3
#include <SDL3/SDL.h>
#else
#include <SDL2/SDL.h>
#endif

#include <sys/stat.h>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <memory>

namespace {

time_t get_mtime_sdl(const std::string& path) {
    struct stat st{};
    return (stat(path.c_str(), &st) == 0) ? st.st_mtime : 0;
}

AppOptions resolve_effective_opts_sdl(const std::string& path, const AppOptions& base) {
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

SDL_HitTestResult SDLCALL sdl_hit_test_cb(SDL_Window*, const SDL_Point*, void* data) {
    auto* opts = static_cast<const AppOptions*>(data);
    return (opts && opts->ghost) ? SDL_HITTEST_NORMAL : SDL_HITTEST_DRAGGABLE;
}

void compose_rgba_bg(RgbaFrame& rf, const AppOptions& opts) {
    if (opts.transparent_bg && !opts.has_bg) return;
    uint8_t br = opts.has_bg ? opts.bg_r : 0;
    uint8_t bg = opts.has_bg ? opts.bg_g : 0;
    uint8_t bb = opts.has_bg ? opts.bg_b : 0;
    for (size_t i = 0; i < rf.pixels.size(); i += 4) {
        uint8_t a = rf.pixels[i + 3];
        rf.pixels[i + 0] = static_cast<uint8_t>((rf.pixels[i + 0] * a + br * (255 - a)) / 255);
        rf.pixels[i + 1] = static_cast<uint8_t>((rf.pixels[i + 1] * a + bg * (255 - a)) / 255);
        rf.pixels[i + 2] = static_cast<uint8_t>((rf.pixels[i + 2] * a + bb * (255 - a)) / 255);
        rf.pixels[i + 3] = 255;
    }
}

}  // namespace

int run_sdl_app(const AppOptions& cli_opts) {
    size_t file_idx = 0;
    AppOptions opts = resolve_effective_opts_sdl(cli_opts.files[file_idx], cli_opts);

    std::string err;
    std::unique_ptr<MediaSource> media(open_media_source(cli_opts.files[file_idx], opts, err));
    if (!media) {
        std::cerr << "Error: " << err << "\n";
        return 1;
    }

#ifdef IGXC_USE_SDL3
    #ifdef __ANDROID__
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
#endif
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::cerr << "Error: SDL_Init failed: " << SDL_GetError() << "\n";
        return 1;
    }
#else
    if (SDL_InitSubSystem(SDL_INIT_VIDEO) != 0) {
        std::cerr << "Error: SDL_InitSubSystem failed: " << SDL_GetError() << "\n";
        return 1;
    }
#endif

    int win_w = 0, win_h = 0;
    compute_target_size(media->natural_width(), media->natural_height(), opts, win_w, win_h);

    SDL_Rect disp{0, 0, 1280, 720};
#ifdef IGXC_USE_SDL3
    SDL_DisplayID did = SDL_GetPrimaryDisplay();
    if (did != 0) SDL_GetDisplayBounds(did, &disp);
#else
    SDL_GetDisplayBounds(0, &disp);
#endif

    int init_x = disp.x + 100, init_y = disp.y + 100;
    if (opts.has_pos) {
        init_x = opts.pos_x;
        init_y = opts.pos_y;
    } else if (!opts.corner.empty()) {
        if (opts.corner == "tl") { init_x = disp.x; init_y = disp.y; }
        else if (opts.corner == "tr") { init_x = disp.x + std::max(0, disp.w - win_w); init_y = disp.y; }
        else if (opts.corner == "bl") { init_x = disp.x; init_y = disp.y + std::max(0, disp.h - win_h); }
        else if (opts.corner == "br") { init_x = disp.x + std::max(0, disp.w - win_w); init_y = disp.y + std::max(0, disp.h - win_h); }
        else if (opts.corner == "center") { init_x = disp.x + std::max(0, (disp.w - win_w) / 2); init_y = disp.y + std::max(0, (disp.h - win_h) / 2); }
    }

#ifdef IGXC_USE_SDL3
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
    SDL_WindowFlags flags = SDL_WINDOW_BORDERLESS | SDL_WINDOW_UTILITY;
    #ifndef __ANDROID__
    if (opts.transparent_bg && !opts.has_bg) flags |= SDL_WINDOW_TRANSPARENT;
#endif
    if (opts.always_on_top) flags |= SDL_WINDOW_ALWAYS_ON_TOP;
    SDL_Window* win = SDL_CreateWindow("iGxC", win_w, win_h, flags);
    if (win) SDL_SetWindowPosition(win, init_x, init_y);
#else
    Uint32 flags = SDL_WINDOW_BORDERLESS | SDL_WINDOW_SKIP_TASKBAR;
    if (opts.always_on_top) flags |= SDL_WINDOW_ALWAYS_ON_TOP;
    SDL_Window* win = SDL_CreateWindow("iGxC", init_x, init_y, win_w, win_h, flags);
#endif

    if (!win) {
        std::cerr << "Error: SDL_CreateWindow failed: " << SDL_GetError() << "\n";
        SDL_Quit();
        return 1;
    }

    if (opts.opacity < 0.999f) {
        SDL_SetWindowOpacity(win, std::max(0.0f, std::min(1.0f, opts.opacity)));
    }

    // Use native hit-test dragging on Windows/Wayland; manual global drag on X11
    const char* vdrv = SDL_GetCurrentVideoDriver();
    const bool is_x11_drv = (vdrv && std::strcmp(vdrv, "x11") == 0);
    if (!is_x11_drv) {
        SDL_SetWindowHitTest(win, sdl_hit_test_cb, &opts);
    }

#ifdef IGXC_USE_SDL3
    SDL_Renderer* ren = SDL_CreateRenderer(win, nullptr);
#else
    #ifdef __ANDROID__
    SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
    SDL_Renderer* ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_SOFTWARE);
#else
    SDL_Renderer* ren = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!ren) ren = SDL_CreateRenderer(win, -1, 0);
#endif
#endif
    if (!ren) {
        std::cerr << "Error: SDL_CreateRenderer failed: " << SDL_GetError() << "\n";
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 1;
    }

    SDL_Texture* tex = nullptr;
    int tex_w = 0, tex_h = 0;

    std::vector<RgbaFrame> cache;
    auto rebuild_cache = [&]() {
        cache.clear();
        if (media->is_video()) return;
        int n = media->frame_count();
        cache.resize(static_cast<size_t>(n));
        for (int i = 0; i < n; ++i) {
            media->get_frame(i, win_w, win_h, cache[static_cast<size_t>(i)]);
            compose_rgba_bg(cache[static_cast<size_t>(i)], opts);
            cache[static_cast<size_t>(i)].delay_ms =
                std::max(10, static_cast<int>(cache[static_cast<size_t>(i)].delay_ms / opts.speed));
        }
    };

    auto upload_and_draw = [&](const RgbaFrame& rf) {
        if (!tex || tex_w != rf.width || tex_h != rf.height) {
            if (tex) SDL_DestroyTexture(tex);
            tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING,
                                    rf.width, rf.height);
            if (tex) SDL_SetTextureBlendMode(tex, SDL_BLENDMODE_BLEND);
            tex_w = rf.width;
            tex_h = rf.height;
        }
        if (tex) {
            SDL_UpdateTexture(tex, nullptr, rf.pixels.data(), rf.width * 4);
            if (opts.transparent_bg && !opts.has_bg) {
                SDL_SetRenderDrawColor(ren, 0, 0, 0, 0);
            } else {
                SDL_SetRenderDrawColor(ren, opts.bg_r, opts.bg_g, opts.bg_b, 255);
            }
            SDL_RenderClear(ren);
#ifdef IGXC_USE_SDL3
            SDL_RenderTexture(ren, tex, nullptr, nullptr);
#else
            SDL_RenderCopy(ren, tex, nullptr, nullptr);
#endif
            SDL_RenderPresent(ren);
        }
    };

    rebuild_cache();

    using clock = std::chrono::steady_clock;
    const auto app_start = clock::now();
    const auto app_end = app_start + std::chrono::duration_cast<clock::duration>(
                                         std::chrono::duration<double>(opts.max_seconds));
    auto item_start = app_start;
    auto next_frame_at = app_start;
    auto next_watch_at = app_start + std::chrono::milliseconds(500);
    time_t last_mtime = get_mtime_sdl(cli_opts.files[file_idx]);

    int cur_idx = 0;
    int loops_done = 0;
    bool paused = false;
    bool need_redraw = true;
    bool running = true;
    bool dragging = false;
#ifdef IGXC_USE_SDL3
    float drag_mx = 0, drag_my = 0;
#else
    int drag_mx = 0, drag_my = 0;
#endif
    int drag_wx = 0, drag_wy = 0;

    auto apply_resize = [&](double factor) {
        int nw = std::max(16, static_cast<int>(std::round(win_w * factor)));
        int nh = std::max(16, static_cast<int>(std::round(win_h * factor)));
        if (nw == win_w && nh == win_h) return;
        win_w = nw; win_h = nh;
        SDL_SetWindowSize(win, win_w, win_h);
        if (!media->is_video()) rebuild_cache();
        need_redraw = true;
    };

    auto switch_file = [&](size_t next_idx) {
        AppOptions nopts = resolve_effective_opts_sdl(cli_opts.files[next_idx], cli_opts);
        std::string nerr;
        std::unique_ptr<MediaSource> nm(open_media_source(cli_opts.files[next_idx], nopts, nerr));
        if (!nm) return false;
        file_idx = next_idx;
        opts = nopts;
        media = std::move(nm);
        compute_target_size(media->natural_width(), media->natural_height(), opts, win_w, win_h);
        SDL_SetWindowSize(win, win_w, win_h);
        rebuild_cache();
        cur_idx = 0;
        loops_done = 0;
        item_start = clock::now();
        next_frame_at = item_start;
        last_mtime = get_mtime_sdl(cli_opts.files[file_idx]);
        need_redraw = true;
        return true;
    };

    if (!media->is_video() && !cache.empty()) {
        next_frame_at = app_start + std::chrono::milliseconds(cache[0].delay_ms);
    }

    RgbaFrame last_video_frame;
    while (running) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
#ifdef IGXC_USE_SDL3
            if (ev.type == SDL_EVENT_QUIT) {
                running = false;
            } else if (ev.type == SDL_EVENT_WINDOW_EXPOSED) {
                need_redraw = true;
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_DOWN && ev.button.button == SDL_BUTTON_LEFT && !opts.ghost && is_x11_drv) {
                dragging = true;
                SDL_GetGlobalMouseState(&drag_mx, &drag_my);
                SDL_GetWindowPosition(win, &drag_wx, &drag_wy);
            } else if (ev.type == SDL_EVENT_MOUSE_MOTION && dragging) {
                float gx = 0, gy = 0;
                SDL_GetGlobalMouseState(&gx, &gy);
                SDL_SetWindowPosition(win, drag_wx + static_cast<int>(gx - drag_mx),
                                      drag_wy + static_cast<int>(gy - drag_my));
            } else if (ev.type == SDL_EVENT_MOUSE_BUTTON_UP && ev.button.button == SDL_BUTTON_LEFT) {
                dragging = false;
            } else if (ev.type == SDL_EVENT_MOUSE_WHEEL && opts.allow_zoom) {
                if (ev.wheel.y > 0) apply_resize(1.1);
                else if (ev.wheel.y < 0) apply_resize(0.9);
            } else if (ev.type == SDL_EVENT_KEY_DOWN) {
                SDL_Keycode k = ev.key.key;
                if ((ev.key.mod & SDL_KMOD_CTRL) && k == SDLK_C) {
                    running = false;
                } else if (k == SDLK_SPACE) {
                    paused = !paused;
                    media->set_paused(paused);
                    next_frame_at = clock::now();
                } else if (k == SDLK_RIGHT && !media->is_video() && cache.size() > 1) {
                    cur_idx = (cur_idx + 1) % static_cast<int>(cache.size());
                    need_redraw = true;
                } else if (k == SDLK_LEFT && !media->is_video() && cache.size() > 1) {
                    cur_idx = (cur_idx - 1 + static_cast<int>(cache.size())) % static_cast<int>(cache.size());
                    need_redraw = true;
                } else if (opts.allow_zoom && (k == SDLK_EQUALS || k == SDLK_PLUS || k == SDLK_KP_PLUS)) {
                    apply_resize(1.1);
                } else if (opts.allow_zoom && (k == SDLK_MINUS || k == SDLK_KP_MINUS)) {
                    apply_resize(0.9);
                }
            }
#else
            if (ev.type == SDL_QUIT) {
                running = false;
            } else if (ev.type == SDL_WINDOWEVENT && ev.window.event == SDL_WINDOWEVENT_EXPOSED) {
                need_redraw = true;
            } else if (ev.type == SDL_MOUSEBUTTONDOWN && ev.button.button == SDL_BUTTON_LEFT && !opts.ghost && is_x11_drv) {
                dragging = true;
                SDL_GetGlobalMouseState(&drag_mx, &drag_my);
                SDL_GetWindowPosition(win, &drag_wx, &drag_wy);
            } else if (ev.type == SDL_MOUSEMOTION && dragging) {
                int gx = 0, gy = 0;
                SDL_GetGlobalMouseState(&gx, &gy);
                SDL_SetWindowPosition(win, drag_wx + (gx - drag_mx), drag_wy + (gy - drag_my));
            } else if (ev.type == SDL_MOUSEBUTTONUP && ev.button.button == SDL_BUTTON_LEFT) {
                dragging = false;
            } else if (ev.type == SDL_MOUSEWHEEL && opts.allow_zoom) {
                if (ev.wheel.y > 0) apply_resize(1.1);
                else if (ev.wheel.y < 0) apply_resize(0.9);
            } else if (ev.type == SDL_KEYDOWN) {
                SDL_Keycode k = ev.key.keysym.sym;
                if ((ev.key.keysym.mod & KMOD_CTRL) && k == SDLK_c) {
                    running = false;
                } else if (k == SDLK_SPACE) {
                    paused = !paused;
                    media->set_paused(paused);
                    next_frame_at = clock::now();
                } else if (k == SDLK_RIGHT && !media->is_video() && cache.size() > 1) {
                    cur_idx = (cur_idx + 1) % static_cast<int>(cache.size());
                    need_redraw = true;
                } else if (k == SDLK_LEFT && !media->is_video() && cache.size() > 1) {
                    cur_idx = (cur_idx - 1 + static_cast<int>(cache.size())) % static_cast<int>(cache.size());
                    need_redraw = true;
                } else if (opts.allow_zoom && (k == SDLK_EQUALS || k == SDLK_PLUS || k == SDLK_KP_PLUS)) {
                    apply_resize(1.1);
                } else if (opts.allow_zoom && (k == SDLK_MINUS || k == SDLK_KP_MINUS)) {
                    apply_resize(0.9);
                }
            }
#endif
        }
        if (!running) break;

        auto now = clock::now();
        if (opts.has_time && now >= app_end) break;

        if (opts.watch && now >= next_watch_at) {
            next_watch_at = now + std::chrono::milliseconds(500);
            time_t mt = get_mtime_sdl(cli_opts.files[file_idx]);
            if (mt != 0 && mt != last_mtime) switch_file(file_idx);
        }

        if (cli_opts.files.size() > 1 && opts.has_each) {
            if (std::chrono::duration<double>(now - item_start).count() >= opts.each_seconds) {
                switch_file((file_idx + 1) % cli_opts.files.size());
            }
        }

        if (media->is_video()) {
            RgbaFrame vf;
            bool got_new = false, looped = false;
            if (!media->step_video_next(win_w, win_h, opts.speed, paused, vf, got_new, looped)) break;
            if (looped) {
                loops_done++;
                if (opts.loop_limit > 0 && loops_done >= opts.loop_limit) {
                    if (cli_opts.files.size() > 1 && !opts.has_each) {
                        switch_file((file_idx + 1) % cli_opts.files.size());
                    } else break;
                }
            }
            if (got_new) {
                compose_rgba_bg(vf, opts);
                last_video_frame = std::move(vf);
                need_redraw = true;
            }
            if (need_redraw && !last_video_frame.pixels.empty()) {
                upload_and_draw(last_video_frame);
                need_redraw = false;
            }
            SDL_Delay(paused ? 30 : 4);
        } else {
            if (!paused && cache.size() > 1 && now >= next_frame_at) {
                int next_i = cur_idx + 1;
                if (next_i >= static_cast<int>(cache.size())) {
                    next_i = 0;
                    loops_done++;
                    if (opts.loop_limit > 0 && loops_done >= opts.loop_limit) {
                        if (cli_opts.files.size() > 1 && !opts.has_each) {
                            switch_file((file_idx + 1) % cli_opts.files.size());
                            continue;
                        } else break;
                    }
                }
                cur_idx = next_i;
                next_frame_at = now + std::chrono::milliseconds(cache[static_cast<size_t>(cur_idx)].delay_ms);
                need_redraw = true;
            }
            if (need_redraw && !cache.empty()) {
                upload_and_draw(cache[static_cast<size_t>(cur_idx)]);
                need_redraw = false;
            }
            SDL_Delay(16);
        }
    }

    if (tex) SDL_DestroyTexture(tex);
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
#ifdef IGXC_USE_SDL3
    SDL_Quit();
#else
    SDL_QuitSubSystem(SDL_INIT_VIDEO);
#endif
    return 0;
}
