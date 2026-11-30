#include "common.hpp"

#define SDL_MAIN_HANDLED
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "imgui_impl_sdlrenderer3.h"

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

#include <dirent.h>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iostream>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace {

bool is_compat_env() {
#ifdef __ANDROID__
    return true;
#elif defined(_WIN32)
    HMODULE ntdll = GetModuleHandleA("ntdll.dll");
    return (ntdll && GetProcAddress(ntdll, "wine_get_version") != nullptr);
#else
    return false;
#endif
}

struct DialogPick {
    std::mutex mtx;
    bool has_open = false;
    std::string open_path;
    bool has_save_igxc = false;
    std::string save_igxc_path;
    bool has_save_exe = false;
    std::string save_exe_path;
};

void SDLCALL on_open_picked(void* ud, const char* const* files, int) {
    if (!files || !files[0]) return;
    auto* dp = static_cast<DialogPick*>(ud);
    std::lock_guard<std::mutex> lk(dp->mtx);
    dp->open_path = files[0];
    dp->has_open = true;
}

void SDLCALL on_save_igxc_picked(void* ud, const char* const* files, int) {
    if (!files || !files[0]) return;
    auto* dp = static_cast<DialogPick*>(ud);
    std::lock_guard<std::mutex> lk(dp->mtx);
    dp->save_igxc_path = files[0];
    dp->has_save_igxc = true;
}

void SDLCALL on_save_exe_picked(void* ud, const char* const* files, int) {
    if (!files || !files[0]) return;
    auto* dp = static_cast<DialogPick*>(ud);
    std::lock_guard<std::mutex> lk(dp->mtx);
    dp->save_exe_path = files[0];
    dp->has_save_exe = true;
}

std::vector<std::string> scan_samples() {
    std::vector<std::string> res;
    std::vector<std::string> dirs = {"samples", "../samples"};
    const char* env_s = std::getenv("IGXC_SAMPLES");
    if (env_s) dirs.insert(dirs.begin(), env_s);

    for (const auto& d : dirs) {
        DIR* dir = opendir(d.c_str());
        if (!dir) continue;
        while (struct dirent* ent = readdir(dir)) {
            if (ent->d_name[0] == '.') continue;
            res.push_back(d + "/" + ent->d_name);
        }
        closedir(dir);
        if (!res.empty()) break;
    }
    std::sort(res.begin(), res.end());
    return res;
}

}  // namespace

int run_sdl_gui(AppOptions opts) {
    if (is_compat_env()) {
        SDL_SetHint(SDL_HINT_RENDER_DRIVER, "software");
    }

    SDL_SetMainReady();
#ifdef __ANDROID__
    SDL_SetHint("SDL_VIDEO_DRIVER", "x11");
#endif
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::cerr << "Error: SDL_Init failed: " << SDL_GetError() << "\n";
        return 1;
    }

    SDL_Window* win = SDL_CreateWindow("iGxC Studio", 980, 660, SDL_WINDOW_RESIZABLE);
    if (!win) {
        std::cerr << "Error: SDL_CreateWindow failed: " << SDL_GetError() << "\n";
        SDL_Quit();
        return 1;
    }

    SDL_Renderer* ren = is_compat_env() ? SDL_CreateRenderer(win, "software") : SDL_CreateRenderer(win, nullptr);
    if (!ren) ren = SDL_CreateRenderer(win, "software");
    if (!ren) {
        SDL_DestroyWindow(win);
        SDL_Quit();
        return 1;
    }
    SDL_ShowWindow(win);
    SDL_RaiseWindow(win);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();
    ImGui_ImplSDL3_InitForSDLRenderer(win, ren);
    ImGui_ImplSDLRenderer3_Init(ren);

    char path_buf[1024]{};
    char out_igxc_buf[1024] = "output.igxc";
    char out_exe_buf[1024] = "output.exe";
    char stub_buf[1024]{};
    if (!opts.files.empty()) {
        std::snprintf(path_buf, sizeof(path_buf), "%s", opts.files[0].c_str());
    }

    float bg_col[3] = {opts.bg_r / 255.0f, opts.bg_g / 255.0f, opts.bg_b / 255.0f};
    float tint_col[3] = {opts.tint_r / 255.0f, opts.tint_g / 255.0f, opts.tint_b / 255.0f};
    float brightness_f = static_cast<float>(opts.brightness);
    float darkness_f = static_cast<float>(opts.darkness);
    float contrast_f = static_cast<float>(opts.contrast);
    float saturation_f = static_cast<float>(opts.saturation);
    float hue_f = static_cast<float>(opts.hue_deg);
    float val_f = static_cast<float>(opts.value_mul);
    float sepia_f = static_cast<float>(opts.sepia);
    float tint_str_f = static_cast<float>(opts.tint_strength);
    float speed_f = static_cast<float>(opts.speed);
    float time_f = static_cast<float>(opts.max_seconds);

    const char* corners[] = {"(default)", "tl", "tr", "bl", "br", "center"};
    int corner_idx = 0;
    const char* rots[] = {"0", "90", "180", "270"};
    int rot_idx = 0;

    std::vector<std::string> samples = scan_samples();
    int sample_idx = -1;

    std::unique_ptr<MediaSource> preview_media;
    SDL_Texture* preview_tex = nullptr;
    int prev_w = 0, prev_h = 0, prev_frame = 0;
    auto prev_next_at = std::chrono::steady_clock::now();
    std::string status_msg = "Select a GIF, image, MP4, SVG, or .igxc file.";
    bool preview_dirty = false;

    auto sync_opts_from_ui = [&]() {
        opts.files.clear();
        if (path_buf[0] != '\0') opts.files.push_back(path_buf);
        opts.bg_r = static_cast<uint8_t>(bg_col[0] * 255.0f);
        opts.bg_g = static_cast<uint8_t>(bg_col[1] * 255.0f);
        opts.bg_b = static_cast<uint8_t>(bg_col[2] * 255.0f);
        opts.tint_r = static_cast<uint8_t>(tint_col[0] * 255.0f);
        opts.tint_g = static_cast<uint8_t>(tint_col[1] * 255.0f);
        opts.tint_b = static_cast<uint8_t>(tint_col[2] * 255.0f);
        opts.brightness = brightness_f;
        opts.darkness = darkness_f;
        opts.contrast = contrast_f;
        opts.saturation = saturation_f;
        opts.hue_deg = hue_f;
        opts.value_mul = val_f;
        opts.sepia = sepia_f;
        opts.tint_strength = tint_str_f;
        opts.speed = speed_f;
        opts.max_seconds = time_f;
        opts.has_time = (time_f > 0.0f);
        opts.corner = (corner_idx == 0) ? "" : corners[corner_idx];
        opts.rotate_deg = rot_idx * 90;
        opts.stub_exe = stub_buf;
    };

    auto reload_preview = [&]() {
        sync_opts_from_ui();
        preview_media.reset();
        if (preview_tex) { SDL_DestroyTexture(preview_tex); preview_tex = nullptr; }
        if (opts.files.empty()) return;
        std::string err;
        preview_media.reset(open_media_source(opts.files[0], opts, err));
        if (!preview_media) {
            status_msg = "Error: " + err;
            return;
        }
        prev_frame = 0;
        prev_next_at = std::chrono::steady_clock::now();
        preview_dirty = true;
        status_msg = "Loaded: " + opts.files[0] + " (" +
                     std::to_string(preview_media->natural_width()) + "x" +
                     std::to_string(preview_media->natural_height()) + ")";
    };

    if (!opts.files.empty()) reload_preview();

    DialogPick dp;
    bool running = true;

    while (running) {
        {
            std::lock_guard<std::mutex> lk(dp.mtx);
            if (dp.has_open) {
                dp.has_open = false;
                std::snprintf(path_buf, sizeof(path_buf), "%s", dp.open_path.c_str());
                reload_preview();
            }
            if (dp.has_save_igxc) {
                dp.has_save_igxc = false;
                std::snprintf(out_igxc_buf, sizeof(out_igxc_buf), "%s", dp.save_igxc_path.c_str());
                sync_opts_from_ui();
                if (!opts.files.empty()) {
                    std::string err;
                    if (compile_to_igxc(opts.files[0], out_igxc_buf, opts, err))
                        status_msg = std::string("Saved .igxc: ") + out_igxc_buf;
                    else
                        status_msg = "Error: " + err;
                }
            }
            if (dp.has_save_exe) {
                dp.has_save_exe = false;
                std::snprintf(out_exe_buf, sizeof(out_exe_buf), "%s", dp.save_exe_path.c_str());
                sync_opts_from_ui();
                if (!opts.files.empty()) {
                    std::string err;
                    if (convert_to_standalone_exe(opts.files[0], out_exe_buf, opts, err))
                        status_msg = std::string("Exported standalone .exe: ") + out_exe_buf;
                    else
                        status_msg = "Error: " + err;
                }
            }
        }

        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            ImGui_ImplSDL3_ProcessEvent(&ev);
            if (ev.type == SDL_EVENT_QUIT || ev.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) {
                running = false;
            }
        }
        if (!running) break;

        if (preview_media) {
            auto now = std::chrono::steady_clock::now();
            RgbaFrame rf;
            bool upload = false;
            if (preview_media->is_video()) {
                bool got = false, looped = false;
                preview_media->step_video_next(360, 360, opts.speed, false, rf, got, looped);
                if (got) upload = true;
            } else if (preview_dirty || (preview_media->frame_count() > 1 && now >= prev_next_at)) {
                int tw = 0, th = 0;
                compute_target_size(preview_media->natural_width(), preview_media->natural_height(), opts, tw, th);
                tw = std::max(1, std::min(tw, 480));
                th = std::max(1, std::min(th, 480));
                preview_media->get_frame(prev_frame, tw, th, rf);
                prev_frame = (prev_frame + 1) % std::max(1, preview_media->frame_count());
                prev_next_at = now + std::chrono::milliseconds(std::max(15, rf.delay_ms));
                preview_dirty = false;
                upload = true;
            }
            if (upload && rf.width > 0 && rf.height > 0) {
                if (!preview_tex || prev_w != rf.width || prev_h != rf.height) {
                    if (preview_tex) SDL_DestroyTexture(preview_tex);
                    preview_tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGBA32,
                                                    SDL_TEXTUREACCESS_STREAMING, rf.width, rf.height);
                    if (preview_tex) SDL_SetTextureBlendMode(preview_tex, SDL_BLENDMODE_BLEND);
                    prev_w = rf.width; prev_h = rf.height;
                }
                if (preview_tex) SDL_UpdateTexture(preview_tex, nullptr, rf.pixels.data(), rf.width * 4);
            }
        }

        ImGui_ImplSDLRenderer3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();

        int ww = 980, wh = 660;
        SDL_GetWindowSize(win, &ww, &wh);
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(ImVec2(static_cast<float>(ww), static_cast<float>(wh)));
        ImGui::Begin("iGxC Studio", nullptr,
                     ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoTitleBar);

        ImGui::Text("iGxC Studio (SDL3)  |  %s", status_msg.c_str());
        ImGui::Separator();

        ImGui::BeginChild("Controls", ImVec2(480, 0), true);
        ImGui::InputText("File", path_buf, sizeof(path_buf));
        ImGui::SameLine();
        if (ImGui::Button("Browse...")) {
            static const SDL_DialogFileFilter flt[] = {
                {"Media & iGxC", "igxc;gif;mp4;mkv;webm;mov;svg;png;jpg;jpeg;bmp;ppm;pgm;pbm"},
                {"All Files", "*"}
            };
            SDL_ShowOpenFileDialog(on_open_picked, &dp, win, flt, 2, nullptr, false);
        }
        ImGui::SameLine();
        if (ImGui::Button("Load")) reload_preview();

        if (!samples.empty()) {
            const char* cur_s = (sample_idx >= 0) ? samples[static_cast<size_t>(sample_idx)].c_str() : "Pick from samples/...";
            if (ImGui::BeginCombo("Samples", cur_s)) {
                for (int i = 0; i < static_cast<int>(samples.size()); ++i) {
                    if (ImGui::Selectable(samples[static_cast<size_t>(i)].c_str(), sample_idx == i)) {
                        sample_idx = i;
                        std::snprintf(path_buf, sizeof(path_buf), "%s", samples[static_cast<size_t>(i)].c_str());
                        reload_preview();
                    }
                }
                ImGui::EndCombo();
            }
        }

        ImGui::SeparatorText("Window & Geometry");
        ImGui::Checkbox("Custom Size", &opts.has_size);
        if (opts.has_size) {
            ImGui::InputInt("Width", &opts.req_w);
            ImGui::InputInt("Height", &opts.req_h);
            ImGui::Checkbox("Ratio Mode (W:H e.g. 9:16)", &opts.is_ratio);
            ImGui::Checkbox("Keep Aspect (-keep)", &opts.keep_aspect);
        }
        ImGui::Checkbox("Enable Zoom (+/- & Wheel)", &opts.allow_zoom);
        ImGui::Checkbox("Always on Top (-top)", &opts.always_on_top);
        ImGui::SameLine();
        ImGui::Checkbox("Click-through (-ghost)", &opts.ghost);
        ImGui::SliderFloat("Opacity", &opts.opacity, 0.1f, 1.0f);
        ImGui::Combo("Corner", &corner_idx, corners, 6);
        ImGui::Checkbox("Custom Position (-pos)", &opts.has_pos);
        if (opts.has_pos) {
            ImGui::InputInt("Pos X", &opts.pos_x);
            ImGui::InputInt("Pos Y", &opts.pos_y);
        }
        bool solid_bg = opts.has_bg;
        if (ImGui::Checkbox("Solid BG Color", &solid_bg)) {
            opts.has_bg = solid_bg;
            opts.transparent_bg = !solid_bg;
        }
        if (opts.has_bg) ImGui::ColorEdit3("BG Color", bg_col);

        ImGui::SeparatorText("Transforms & Playback");
        bool dirty = false;
        dirty |= ImGui::Checkbox("Flip H", &opts.flip_h);
        ImGui::SameLine();
        dirty |= ImGui::Checkbox("Flip V", &opts.flip_v);
        dirty |= ImGui::Combo("Rotate", &rot_idx, rots, 4);
        ImGui::SliderFloat("Speed", &speed_f, 0.1f, 4.0f);
        ImGui::InputInt("Loop Limit (0=inf)", &opts.loop_limit);
        ImGui::InputFloat("Auto-close Sec (0=off)", &time_f);
        ImGui::SliderInt("Audio Volume", &opts.volume, 0, 100);

        ImGui::SeparatorText("Color & Filter Effects");
        dirty |= ImGui::SliderFloat("Brightness", &brightness_f, -1.0f, 1.0f);
        dirty |= ImGui::SliderFloat("Darkness", &darkness_f, 0.0f, 1.0f);
        dirty |= ImGui::SliderFloat("Contrast", &contrast_f, 0.0f, 3.0f);
        dirty |= ImGui::SliderFloat("Saturation", &saturation_f, 0.0f, 3.0f);
        dirty |= ImGui::SliderFloat("Hue (deg)", &hue_f, -180.0f, 180.0f);
        dirty |= ImGui::SliderFloat("Value Mul", &val_f, 0.0f, 2.5f);
        dirty |= ImGui::SliderFloat("Sepia", &sepia_f, 0.0f, 1.0f);
        dirty |= ImGui::Checkbox("Invert", &opts.invert);
        dirty |= ImGui::Checkbox("Tint", &opts.has_tint);
        if (opts.has_tint) {
            dirty |= ImGui::ColorEdit3("Tint Color", tint_col);
            dirty |= ImGui::SliderFloat("Tint Strength", &tint_str_f, 0.0f, 1.0f);
        }
        if (dirty && !opts.files.empty()) reload_preview();

        ImGui::SeparatorText("Export & Launch");
        if (ImGui::Button("Launch Floating Window", ImVec2(-1, 34))) {
            sync_opts_from_ui();
            if (!opts.files.empty()) {
                SDL_HideWindow(win);
                run_sdl_app(opts);
                SDL_ShowWindow(win);
                SDL_RaiseWindow(win);
            }
        }
        ImGui::InputText(".igxc Out", out_igxc_buf, sizeof(out_igxc_buf));
        ImGui::SameLine();
        if (ImGui::Button("Save .igxc")) {
            static const SDL_DialogFileFilter flt[] = {{"iGxC Package", "igxc"}};
            SDL_ShowSaveFileDialog(on_save_igxc_picked, &dp, win, flt, 1, out_igxc_buf);
        }
        ImGui::InputText(".exe Out", out_exe_buf, sizeof(out_exe_buf));
        ImGui::SameLine();
        if (ImGui::Button("Export .exe")) {
            static const SDL_DialogFileFilter flt[] = {{"Windows Executable", "exe"}};
            SDL_ShowSaveFileDialog(on_save_exe_picked, &dp, win, flt, 1, out_exe_buf);
        }
        ImGui::InputText("Win Stub (opt)", stub_buf, sizeof(stub_buf));
        ImGui::EndChild();

        ImGui::SameLine();
        ImGui::BeginChild("Preview", ImVec2(0, 0), true);
        ImGui::Text("Live Preview");
        ImGui::Separator();
        if (preview_tex && prev_w > 0 && prev_h > 0) {
            ImVec2 avail = ImGui::GetContentRegionAvail();
            float s = std::min(avail.x / prev_w, avail.y / prev_h);
            s = std::min(s, 1.0f);
            if (s < 0.1f) s = 0.1f;
            ImGui::Image((ImTextureID)(intptr_t)preview_tex, ImVec2(prev_w * s, prev_h * s));
        } else {
            ImGui::TextWrapped("No media loaded. Click 'Browse...' or pick a file from Samples.");
        }
        ImGui::EndChild();

        ImGui::End();
        ImGui::Render();
        SDL_SetRenderDrawColor(ren, 22, 24, 28, 255);
        SDL_RenderClear(ren);
        ImGui_ImplSDLRenderer3_RenderDrawData(ImGui::GetDrawData(), ren);
        SDL_RenderPresent(ren);
        SDL_Delay(16);
    }

    preview_media.reset();
    if (preview_tex) SDL_DestroyTexture(preview_tex);
    ImGui_ImplSDLRenderer3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_DestroyRenderer(ren);
    SDL_DestroyWindow(win);
    SDL_Quit();
    return 0;
}
