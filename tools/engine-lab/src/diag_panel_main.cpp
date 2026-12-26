#include "json_escape.hpp"
#include "physics_diag_model.hpp"

#include <SDL3/SDL.h>
#include <SDL3/SDL_gpu.h>
#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_sdlgpu3.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace fs = std::filesystem;

namespace {

const char* fmt_opt(const std::optional<double>& v, char* buf, std::size_t n, const char* fmt = "%.6g") {
    if (!v.has_value()) return "Unknown (not sampled)";
    std::snprintf(buf, n, fmt, *v);
    return buf;
}

const char* fmt_opt_int(const std::optional<int>& v, char* buf, std::size_t n) {
    if (!v.has_value()) return "Unknown (not sampled)";
    std::snprintf(buf, n, "%d", *v);
    return buf;
}

const char* fmt_opt_vec2(const std::optional<double>& a, const std::optional<double>& b, char* buf, std::size_t n) {
    if (!a.has_value() || !b.has_value()) return "Unknown (not sampled)";
    std::snprintf(buf, n, "(%.6g, %.6g)", *a, *b);
    return buf;
}

std::string json_escape(const std::string& s) {
    return forzero_lab::json_escape_content(s);
}

void draw_series_chart(
    const char* title,
    const forzero_lab::DiagSession& session,
    const std::vector<std::size_t>& visible,
    int selected_tick,
    const std::function<std::optional<double>(const forzero_lab::DiagRecord&)>& getter,
    ImU32 color,
    float height = 66.0f) {
    ImGui::TextUnformatted(title);
    const ImVec2 size(std::max(120.0f, ImGui::GetContentRegionAvail().x), height);
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const ImVec2 p1(p0.x + size.x, p0.y + size.y);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p0, p1, IM_COL32(22, 26, 34, 255), 3.0f);
    dl->AddRect(p0, p1, IM_COL32(60, 70, 88, 255), 3.0f);

    double vmin = 0.0, vmax = 0.0;
    int valid_count = 0;
    for (std::size_t idx : visible) {
        const auto val = getter(session.records[idx]);
        if (!val.has_value()) continue;
        if (valid_count == 0) {
            vmin = vmax = *val;
        } else {
            vmin = std::min(vmin, *val);
            vmax = std::max(vmax, *val);
        }
        ++valid_count;
    }

    if (valid_count == 0) {
        dl->AddText(ImVec2(p0.x + 8.0f, p0.y + height * 0.5f - 7.0f), IM_COL32(140, 150, 165, 255), "No samples in current filter");
        ImGui::Dummy(size);
        return;
    }

    const double raw_vmin = vmin;
    const double raw_vmax = vmax;
    if (std::abs(vmax - vmin) < 1e-9) {
        vmin -= 0.5;
        vmax += 0.5;
    }
    const double pad = (vmax - vmin) * 0.08;
    vmin -= pad;
    vmax += pad;

    const float span_t = static_cast<float>(std::max(1, session.max_tick - session.min_tick));
    auto map_x = [&](int tick) {
        return p0.x + 6.0f + (static_cast<float>(tick - session.min_tick) / span_t) * (size.x - 12.0f);
    };
    auto map_y = [&](double v) {
        const float t = static_cast<float>((v - vmin) / (vmax - vmin));
        return p1.y - 5.0f - t * (size.y - 24.0f);
    };

    // Draw line segments ONLY between adjacent sampled ticks (gap > 1 breaks line instead of inventing zeros).
    bool have_prev = false;
    int prev_tick = 0;
    ImVec2 prev_pt{};
    for (std::size_t idx : visible) {
        const auto& rec = session.records[idx];
        const auto val = getter(rec);
        if (!val.has_value()) {
            have_prev = false;
            continue;
        }
        const ImVec2 pt(map_x(rec.tick), map_y(*val));
        if (have_prev && rec.tick - prev_tick == 1) {
            dl->AddLine(prev_pt, pt, color, 1.5f);
        }
        dl->AddCircleFilled(pt, 2.0f, color);
        prev_pt = pt;
        prev_tick = rec.tick;
        have_prev = true;
    }

    // Playhead cursor line
    const float cx = map_x(selected_tick);
    dl->AddLine(ImVec2(cx, p0.y), ImVec2(cx, p1.y), IM_COL32(255, 230, 120, 220), 1.5f);

    char lbl[96];
    std::snprintf(lbl, sizeof(lbl), "max %.4g | min %.4g | n=%d", raw_vmax, raw_vmin, valid_count);
    dl->AddText(ImVec2(p0.x + 6.0f, p0.y + 3.0f), IM_COL32(190, 200, 215, 220), lbl);
    ImGui::Dummy(size);
}

void draw_normal_diagram(const forzero_lab::DiagRecord* rec) {
    const float side = 136.0f;
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const ImVec2 p1(p0.x + side, p0.y + side);
    const ImVec2 c(p0.x + side * 0.5f, p0.y + side * 0.5f);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    dl->AddRectFilled(p0, p1, IM_COL32(20, 24, 32, 255), 4.0f);
    dl->AddRect(p0, p1, IM_COL32(60, 70, 88, 255), 4.0f);
    dl->AddLine(ImVec2(p0.x + 6, c.y), ImVec2(p1.x - 6, c.y), IM_COL32(55, 65, 80, 255));
    dl->AddLine(ImVec2(c.x, p0.y + 6), ImVec2(c.x, p1.y - 6), IM_COL32(55, 65, 80, 255));
    dl->AddCircle(c, 48.0f, IM_COL32(70, 82, 100, 255), 32);

    if (rec && rec->normal_x.has_value() && rec->normal_z.has_value()) {
        const double nx = *rec->normal_x;
        const double nz = *rec->normal_z;
        const ImVec2 tip(c.x + static_cast<float>(nx * 46.0), c.y + static_cast<float>(nz * 46.0));
        dl->AddLine(c, tip, IM_COL32(255, 110, 90, 255), 2.5f);
        dl->AddCircleFilled(tip, 4.0f, IM_COL32(255, 110, 90, 255));
        dl->AddText(ImVec2(p0.x + 6, p1.y - 18), IM_COL32(235, 160, 145, 255), "n=(nx,nz)");
    } else {
        dl->AddText(ImVec2(p0.x + 12, c.y - 8), IM_COL32(150, 160, 175, 255), "n: Unknown");
    }
    ImGui::Dummy(ImVec2(side, side));
}

bool capture_frame_bmp(
    SDL_GPUDevice* device,
    SDL_Window* window,
    SDL_GPUTextureFormat fmt,
    ImDrawData* draw_data,
    const fs::path& out_path) {
    int win_w = 0, win_h = 0;
    SDL_GetWindowSizeInPixels(window, &win_w, &win_h);
    if (win_w <= 0 || win_h <= 0) return false;

    SDL_GPUTextureCreateInfo tinfo{};
    tinfo.type = SDL_GPU_TEXTURETYPE_2D;
    tinfo.format = fmt;
    tinfo.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    tinfo.width = static_cast<Uint32>(win_w);
    tinfo.height = static_cast<Uint32>(win_h);
    tinfo.layer_count_or_depth = 1;
    tinfo.num_levels = 1;
    SDL_GPUTexture* cap = SDL_CreateGPUTexture(device, &tinfo);
    if (!cap) return false;

    SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(device);
    if (!cmd) {
        SDL_ReleaseGPUTexture(device, cap);
        return false;
    }

    SDL_GPUTexture* swapchain = nullptr;
    Uint32 sw_w = 0, sw_h = 0;
    if (!SDL_WaitAndAcquireGPUSwapchainTexture(cmd, window, &swapchain, &sw_w, &sw_h) || !swapchain) {
        SDL_CancelGPUCommandBuffer(cmd);
        SDL_ReleaseGPUTexture(device, cap);
        return false;
    }

    ImGui_ImplSDLGPU3_PrepareDrawData(draw_data, cmd);

    SDL_GPUColorTargetInfo ct{};
    ct.texture = cap;
    ct.clear_color = {0.06f, 0.08f, 0.11f, 1.0f};
    ct.load_op = SDL_GPU_LOADOP_CLEAR;
    ct.store_op = SDL_GPU_STOREOP_STORE;
    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &ct, 1, nullptr);
    ImGui_ImplSDLGPU3_RenderDrawData(draw_data, cmd, pass);
    SDL_EndGPURenderPass(pass);

    SDL_GPUBlitInfo blit{};
    blit.source.texture = cap;
    blit.source.w = static_cast<Uint32>(win_w);
    blit.source.h = static_cast<Uint32>(win_h);
    blit.destination.texture = swapchain;
    blit.destination.w = sw_w;
    blit.destination.h = sw_h;
    blit.load_op = SDL_GPU_LOADOP_DONT_CARE;
    blit.filter = SDL_GPU_FILTER_LINEAR;
    SDL_BlitGPUTexture(cmd, &blit);

    const Uint32 bytes = static_cast<Uint32>(win_w * win_h * 4);
    SDL_GPUTransferBufferCreateInfo tbinfo{SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD, bytes, 0};
    SDL_GPUTransferBuffer* dl = SDL_CreateGPUTransferBuffer(device, &tbinfo);
    if (!dl) {
        SDL_SubmitGPUCommandBuffer(cmd);
        SDL_ReleaseGPUTexture(device, cap);
        return false;
    }

    SDL_GPUCopyPass* cp = SDL_BeginGPUCopyPass(cmd);
    SDL_GPUTextureRegion reg{};
    reg.texture = cap;
    reg.w = static_cast<Uint32>(win_w);
    reg.h = static_cast<Uint32>(win_h);
    reg.d = 1;
    SDL_GPUTextureTransferInfo dst{dl, 0, static_cast<Uint32>(win_w), static_cast<Uint32>(win_h)};
    SDL_DownloadFromGPUTexture(cp, &reg, &dst);
    SDL_EndGPUCopyPass(cp);

    SDL_GPUFence* fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    if (fence) {
        SDL_WaitForGPUFences(device, true, &fence, 1);
        SDL_ReleaseGPUFence(device, fence);
    }
    SDL_ReleaseGPUTexture(device, cap);

    void* pixels = SDL_MapGPUTransferBuffer(device, dl, false);
    bool saved = false;
    if (pixels) {
        SDL_PixelFormat src_fmt = SDL_PIXELFORMAT_RGBA32;
        if (fmt == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM || fmt == SDL_GPU_TEXTUREFORMAT_B8G8R8A8_UNORM_SRGB) {
            src_fmt = SDL_PIXELFORMAT_BGRA32;
        }
        SDL_Surface* surf = SDL_CreateSurfaceFrom(win_w, win_h, src_fmt, pixels, win_w * 4);
        if (surf) {
            fs::create_directories(out_path.parent_path());
            saved = SDL_SaveBMP(surf, out_path.string().c_str());
            SDL_DestroySurface(surf);
        }
        SDL_UnmapGPUTransferBuffer(device, dl);
    }
    SDL_ReleaseGPUTransferBuffer(device, dl);
    return saved;
}

void push_key(SDL_WindowID win_id, SDL_Scancode sc, SDL_Keycode kc) {
    SDL_Event down{};
    down.type = SDL_EVENT_KEY_DOWN;
    down.key.windowID = win_id;
    down.key.scancode = sc;
    down.key.key = kc;
    down.key.down = true;
    SDL_PushEvent(&down);

    SDL_Event up{};
    up.type = SDL_EVENT_KEY_UP;
    up.key.windowID = win_id;
    up.key.scancode = sc;
    up.key.key = kc;
    up.key.down = false;
    SDL_PushEvent(&up);
}

void push_mouse_move(SDL_WindowID win_id, float x, float y, bool left_down = false) {
    SDL_Event mv{};
    mv.type = SDL_EVENT_MOUSE_MOTION;
    mv.motion.windowID = win_id;
    mv.motion.state = left_down ? SDL_BUTTON_LMASK : 0;
    mv.motion.x = x;
    mv.motion.y = y;
    SDL_PushEvent(&mv);
}

void push_mouse_button(SDL_WindowID win_id, float x, float y, bool down) {
    SDL_Event ev{};
    ev.type = down ? SDL_EVENT_MOUSE_BUTTON_DOWN : SDL_EVENT_MOUSE_BUTTON_UP;
    ev.button.windowID = win_id;
    ev.button.button = SDL_BUTTON_LEFT;
    ev.button.x = x;
    ev.button.y = y;
    ev.button.down = down;
    ev.button.clicks = 1;
    SDL_PushEvent(&ev);
}

} // namespace

int main(int argc, char** argv) {
    std::string log_path;
    std::string select_pair = "ALL";
    int initial_tick = -1;
    std::string screenshot_path;
    std::string verify_json_path;
    int exit_after_frames = -1;
    int win_w = 1360;
    int win_h = 840;

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--log" && i + 1 < argc) log_path = argv[++i];
        else if (arg == "--select-pair" && i + 1 < argc) select_pair = argv[++i];
        else if (arg == "--seek-tick" && i + 1 < argc) initial_tick = std::stoi(argv[++i]);
        else if (arg == "--screenshot" && i + 1 < argc) screenshot_path = argv[++i];
        else if (arg == "--verify-interactions" && i + 1 < argc) verify_json_path = argv[++i];
        else if (arg == "--exit-after-frames" && i + 1 < argc) exit_after_frames = std::stoi(argv[++i]);
        else if (arg == "--width" && i + 1 < argc) win_w = std::stoi(argv[++i]);
        else if (arg == "--height" && i + 1 < argc) win_h = std::stoi(argv[++i]);
        else {
            std::cerr << "Usage: forzero_lab_diag_panel --log <run.log> [--select-pair <pair>] [--seek-tick <N>] "
                         "[--screenshot <out.bmp>] [--verify-interactions <out.json>] [--exit-after-frames <N>]\n";
            return 2;
        }
    }

    if (log_path.empty()) {
        std::cerr << "Error: --log <path> is required (no hardcoded sample path)\n";
        return 2;
    }

    forzero_lab::DiagSession session;
    try {
        session = forzero_lab::load_diag_log(log_path);
    } catch (const std::exception& e) {
        std::cerr << "Failed to load log: " << e.what() << "\n";
        return 1;
    }

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        std::cerr << "SDL_Init failed: " << SDL_GetError() << "\n";
        return 1;
    }

    SDL_Window* window = SDL_CreateWindow(
        "FORZERO 2 Engine Lab - Physics Diagnostic Panel (Read-Only)",
        win_w, win_h, SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!window) {
        std::cerr << "SDL_CreateWindow failed: " << SDL_GetError() << "\n";
        SDL_Quit();
        return 1;
    }

    // Match FORZERO 2 Windows renderer (Vulkan / SPIR-V).
    SDL_GPUDevice* device = SDL_CreateGPUDevice(SDL_GPU_SHADERFORMAT_SPIRV, false, nullptr);
    if (!device) {
        std::cerr << "SDL_CreateGPUDevice failed: " << SDL_GetError() << "\n";
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }
    if (!SDL_ClaimWindowForGPUDevice(device, window)) {
        std::cerr << "SDL_ClaimWindowForGPUDevice failed: " << SDL_GetError() << "\n";
        SDL_DestroyGPUDevice(device);
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    const SDL_GPUTextureFormat sw_fmt = SDL_GetGPUSwapchainTextureFormat(device, window);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr; // keep workspace clean
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 0.0f;
    style.FrameRounding = 3.0f;
    style.ItemSpacing = ImVec2(8.0f, 5.0f);

    if (!ImGui_ImplSDL3_InitForSDLGPU(window)) {
        std::cerr << "ImGui_ImplSDL3_InitForSDLGPU failed\n";
        return 1;
    }
    ImGui_ImplSDLGPU3_InitInfo gpu_info{};
    gpu_info.Device = device;
    gpu_info.ColorTargetFormat = sw_fmt;
    gpu_info.MSAASamples = SDL_GPU_SAMPLECOUNT_1;
    if (!ImGui_ImplSDLGPU3_Init(&gpu_info)) {
        std::cerr << "ImGui_ImplSDLGPU3_Init failed\n";
        return 1;
    }

    // Playback / UI state (pause affects ONLY log playback).
    bool paused = true;
    int current_tick = session.records.empty() ? 0 : (initial_tick >= 0 ? initial_tick : session.min_tick);
    current_tick = std::clamp(current_tick, session.min_tick, session.max_tick);
    int jump_tick_input = current_tick;
    double play_accum = 0.0;
    std::string active_pair = select_pair;
    auto visible_indices = forzero_lab::filter_records_by_pair(session, active_pair);

    // Track exact widget rects for real SDL event interaction testing.
    ImVec2 pause_btn_center{0, 0};
    ImVec2 slider_min{0, 0}, slider_max{0, 0};
    ImVec2 next_btn_center{0, 0};

    bool verify_mode = !verify_json_path.empty();
    bool saw_pause_toggle = false;
    bool saw_next_step = false;
    bool saw_drag_seek = false;
    bool saw_resize = false;
    bool saw_want_capture_mouse = false;
    int tick_before_drag = current_tick;
    int tick_after_drag = current_tick;
    int tick_after_next = current_tick;
    int resized_w = win_w, resized_h = win_h;
    bool paused_after_space = paused;
    bool paused_after_click = paused;

    Uint64 last_ns = SDL_GetTicksNS();
    bool running = true;
    int frame = 0;

    while (running) {
        const Uint64 now_ns = SDL_GetTicksNS();
        const double dt = static_cast<double>(now_ns - last_ns) / 1e9;
        last_ns = now_ns;

        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            ImGui_ImplSDL3_ProcessEvent(&ev);
            if (ev.type == SDL_EVENT_QUIT) running = false;
            if (ev.type == SDL_EVENT_WINDOW_RESIZED) {
                saw_resize = true;
                resized_w = ev.window.data1;
                resized_h = ev.window.data2;
            }
            if (ev.type == SDL_EVENT_KEY_DOWN && !ev.key.repeat) {
                if (ev.key.scancode == SDL_SCANCODE_SPACE && !io.WantTextInput) {
                    paused = !paused;
                } else if (ev.key.scancode == SDL_SCANCODE_RIGHT && !io.WantTextInput && !visible_indices.empty()) {
                    for (std::size_t idx : visible_indices) {
                        if (session.records[idx].tick > current_tick) {
                            current_tick = session.records[idx].tick;
                            break;
                        }
                    }
                } else if (ev.key.scancode == SDL_SCANCODE_LEFT && !io.WantTextInput && !visible_indices.empty()) {
                    for (auto it = visible_indices.rbegin(); it != visible_indices.rend(); ++it) {
                        if (session.records[*it].tick < current_tick) {
                            current_tick = session.records[*it].tick;
                            break;
                        }
                    }
                }
            }
        }

        // Scripted real SDL input verification stages (spread across frames so ImGui sees press/drag/release)
        if (verify_mode) {
            const SDL_WindowID wid = SDL_GetWindowID(window);
            const float sy = (slider_min.y + slider_max.y) * 0.5f;
            const float sx0 = slider_min.x + (slider_max.x - slider_min.x) * 0.05f;
            const float sx1 = slider_min.x + (slider_max.x - slider_min.x) * 0.14f;
            if (frame == 4) {
                push_key(wid, SDL_SCANCODE_SPACE, SDLK_SPACE);
            } else if (frame == 6) {
                paused_after_space = paused;
                saw_pause_toggle = !paused;
                push_mouse_move(wid, pause_btn_center.x, pause_btn_center.y);
            } else if (frame == 7) {
                push_mouse_button(wid, pause_btn_center.x, pause_btn_center.y, true);
            } else if (frame == 8) {
                push_mouse_button(wid, pause_btn_center.x, pause_btn_center.y, false);
            } else if (frame == 10) {
                paused_after_click = paused;
                tick_before_drag = current_tick;
                push_mouse_move(wid, sx0, sy);
            } else if (frame == 11) {
                push_mouse_button(wid, sx0, sy, true);
            } else if (frame == 12) {
                push_mouse_move(wid, sx1, sy, true);
            } else if (frame == 13) {
                push_mouse_button(wid, sx1, sy, false);
            } else if (frame == 15) {
                tick_after_drag = current_tick;
                saw_drag_seek = (tick_after_drag != tick_before_drag);
                push_mouse_move(wid, next_btn_center.x, next_btn_center.y);
            } else if (frame == 16) {
                push_mouse_button(wid, next_btn_center.x, next_btn_center.y, true);
            } else if (frame == 17) {
                push_mouse_button(wid, next_btn_center.x, next_btn_center.y, false);
            } else if (frame == 19) {
                tick_after_next = current_tick;
                saw_next_step = (tick_after_next != tick_after_drag);
                SDL_SetWindowSize(window, 1180, 740);
            }
        }

        if (!paused && !session.records.empty()) {
            play_accum += dt * session.meta.step_hz;
            const int advance = static_cast<int>(play_accum);
            if (advance > 0) {
                play_accum -= static_cast<double>(advance);
                current_tick += advance;
                if (current_tick > session.max_tick) current_tick = session.min_tick;
            }
        }

        ImGui_ImplSDLGPU3_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();

        if (io.WantCaptureMouse) saw_want_capture_mouse = true;

        int cur_w = 0, cur_h = 0;
        SDL_GetWindowSize(window, &cur_w, &cur_h);
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(ImVec2(static_cast<float>(cur_w), static_cast<float>(cur_h)));
        ImGui::Begin(
            "FORZERO 2 Physics Diagnostic Panel",
            nullptr,
            ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoCollapse);

        // Header
        ImGui::TextColored(ImVec4(0.45f, 0.85f, 1.0f, 1.0f), "FORZERO 2 Physics Diagnostic Panel (Read-Only)");
        ImGui::SameLine();
        ImGui::TextDisabled("| Dear ImGui %s | SDL3 %d.%d.%d | SDL_GPU | Driver: %s",
            IMGUI_VERSION, SDL_MAJOR_VERSION, SDL_MINOR_VERSION, SDL_MICRO_VERSION,
            SDL_GetGPUDeviceDriver(device));
        ImGui::Text("Log: %s", session.meta.file_path.c_str());
        char b1[64], b2[64], b3[64];
        ImGui::Text("Course: %s  |  Seed: %s  |  Density: %s  |  Fleet: %s  |  Step: %.1f Hz (%s)",
            session.meta.course ? session.meta.course->c_str() : "Unknown",
            fmt_opt_int(session.meta.seed, b1, sizeof(b1)),
            fmt_opt_int(session.meta.density, b2, sizeof(b2)),
            fmt_opt_int(session.meta.fleet, b3, sizeof(b3)),
            session.meta.step_hz,
            session.meta.step_hz_source.c_str());
        ImGui::Text("Records: %zu  (CONTACT=%d, RECOVERY=%d, EXIT=%d)  |  Gaps: %d  (unsampled ticks=%d)  |  Range: [%d..%d]",
            session.records.size(), session.contact_count, session.recovery_count, session.exit_count,
            session.gap_count, session.total_missing_ticks, session.min_tick, session.max_tick);
        ImGui::Separator();

        // Controls row: pair filter + playback controls (pause affects log playback only)
        ImGui::SetNextItemWidth(220.0f);
        if (ImGui::BeginCombo("Contact Pair", active_pair.c_str())) {
            bool sel = (active_pair == "ALL");
            if (ImGui::Selectable("ALL", sel)) {
                active_pair = "ALL";
                visible_indices = forzero_lab::filter_records_by_pair(session, active_pair);
            }
            for (const auto& p : session.pairs) {
                sel = (active_pair == p);
                if (ImGui::Selectable(p.c_str(), sel)) {
                    active_pair = p;
                    visible_indices = forzero_lab::filter_records_by_pair(session, active_pair);
                }
            }
            ImGui::EndCombo();
        }
        ImGui::SameLine();
        if (ImGui::Button(paused ? "Play Log (Space)" : "Pause Log (Space)")) {
            paused = !paused;
        }
        {
            const ImVec2 mn = ImGui::GetItemRectMin();
            const ImVec2 mx = ImGui::GetItemRectMax();
            pause_btn_center = ImVec2((mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f);
        }
        ImGui::SameLine();
        if (ImGui::Button("Prev Rec") && !visible_indices.empty()) {
            for (auto it = visible_indices.rbegin(); it != visible_indices.rend(); ++it) {
                if (session.records[*it].tick < current_tick) { current_tick = session.records[*it].tick; break; }
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Next Rec") && !visible_indices.empty()) {
            for (std::size_t idx : visible_indices) {
                if (session.records[idx].tick > current_tick) { current_tick = session.records[idx].tick; break; }
            }
        }
        {
            const ImVec2 mn = ImGui::GetItemRectMin();
            const ImVec2 mx = ImGui::GetItemRectMax();
            next_btn_center = ImVec2((mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f);
        }
        ImGui::SameLine();
        if (ImGui::Button("-1 Tick") && current_tick > session.min_tick) --current_tick;
        ImGui::SameLine();
        if (ImGui::Button("+1 Tick") && current_tick < session.max_tick) ++current_tick;
        ImGui::SameLine();
        if (ImGui::Button("Jump EXIT")) {
            for (const auto& r : session.records) {
                if (r.kind == forzero_lab::DiagEventKind::Exit) { current_tick = r.tick; break; }
            }
        }
        ImGui::SameLine();
        ImGui::SetNextItemWidth(100.0f);
        ImGui::InputInt("##JumpTick", &jump_tick_input, 0, 0);
        ImGui::SameLine();
        if (ImGui::Button("Go")) {
            current_tick = std::clamp(jump_tick_input, session.min_tick, session.max_tick);
        }

        // Timeline scrubber with event markers
        ImGui::SetNextItemWidth(-1.0f);
        ImGui::SliderInt("##Timeline", &current_tick, session.min_tick, session.max_tick, "Log Tick: %d");
        slider_min = ImGui::GetItemRectMin();
        slider_max = ImGui::GetItemRectMax();

        // Event marker strip under timeline
        {
            const ImVec2 strip_p0 = ImGui::GetCursorScreenPos();
            const float strip_w = std::max(100.0f, ImGui::GetContentRegionAvail().x);
            const ImVec2 strip_p1(strip_p0.x + strip_w, strip_p0.y + 14.0f);
            ImDrawList* dl = ImGui::GetWindowDrawList();
            dl->AddRectFilled(strip_p0, strip_p1, IM_COL32(25, 29, 38, 255), 2.0f);
            const float span = static_cast<float>(std::max(1, session.max_tick - session.min_tick));
            for (std::size_t idx : visible_indices) {
                const auto& r = session.records[idx];
                const float x = strip_p0.x + (static_cast<float>(r.tick - session.min_tick) / span) * strip_w;
                ImU32 col = IM_COL32(235, 95, 80, 220); // CONTACT
                if (r.kind == forzero_lab::DiagEventKind::Recovery) col = IM_COL32(240, 190, 75, 220);
                else if (r.kind == forzero_lab::DiagEventKind::Exit) col = IM_COL32(80, 225, 130, 255);
                dl->AddLine(ImVec2(x, strip_p0.y + 1.0f), ImVec2(x, strip_p1.y - 1.0f), col, r.kind == forzero_lab::DiagEventKind::Exit ? 3.0f : 1.5f);
            }
            const float cx = strip_p0.x + (static_cast<float>(current_tick - session.min_tick) / span) * strip_w;
            dl->AddLine(ImVec2(cx, strip_p0.y), ImVec2(cx, strip_p1.y), IM_COL32(255, 255, 255, 255), 2.0f);
            ImGui::Dummy(ImVec2(strip_w, 16.0f));
        }

        // Exact match check at current_tick (do NOT silently substitute neighboring tick!)
        std::vector<const forzero_lab::DiagRecord*> exact_matches;
        const forzero_lab::DiagRecord* nearest = nullptr;
        int best_dist = std::numeric_limits<int>::max();
        for (std::size_t idx : visible_indices) {
            const auto& r = session.records[idx];
            if (r.tick == current_tick) exact_matches.push_back(&r);
            const int d = std::abs(r.tick - current_tick);
            if (d < best_dist) { best_dist = d; nearest = &r; }
        }
        const forzero_lab::DiagRecord* active_rec = exact_matches.empty() ? nullptr : exact_matches.front();

        if (!active_rec) {
            ImGui::TextColored(ImVec4(0.95f, 0.72f, 0.25f, 1.0f),
                "TICK %d NOT SAMPLED (gap in log; nearest sampled tick = %s). Unsampled values are shown as Unknown, never 0.",
                current_tick, nearest ? std::to_string(nearest->tick).c_str() : "none");
        } else {
            const ImVec4 badge = active_rec->kind == forzero_lab::DiagEventKind::Contact ? ImVec4(1.0f, 0.42f, 0.36f, 1.0f)
                : active_rec->kind == forzero_lab::DiagEventKind::Recovery ? ImVec4(0.95f, 0.78f, 0.30f, 1.0f)
                : ImVec4(0.35f, 0.92f, 0.55f, 1.0f);
            ImGui::TextColored(badge, "[%s] tick=%d  t=%.4fs  pair=%s  line=%zu",
                forzero_lab::diag_event_kind_name(active_rec->kind),
                active_rec->tick,
                active_rec->tick / session.meta.step_hz,
                active_rec->pair.empty() ? "(none)" : active_rec->pair.c_str(),
                active_rec->source_line_no);
        }

        ImGui::Separator();

        // Two-column main workspace: Inspector (left) + Time-Series Charts (right)
        if (ImGui::BeginTable("MainLayout", 2, ImGuiTableFlags_Resizable | ImGuiTableFlags_BordersInnerV)) {
            ImGui::TableSetupColumn("Inspector", ImGuiTableColumnFlags_WidthFixed, 510.0f);
            ImGui::TableSetupColumn("TimelineCharts", ImGuiTableColumnFlags_WidthStretch);
            ImGui::TableNextRow();

            ImGui::TableSetColumnIndex(0);
            ImGui::TextUnformatted("Physics Step Inspector (missing fields = Unknown)");
            if (ImGui::BeginTable("Fields", 2, ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingFixedFit)) {
                ImGui::TableSetupColumn("Field", ImGuiTableColumnFlags_WidthFixed, 170.0f);
                ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch);
                ImGui::TableHeadersRow();
                auto row = [&](const char* k, const char* v) {
                    ImGui::TableNextRow();
                    ImGui::TableSetColumnIndex(0); ImGui::TextUnformatted(k);
                    ImGui::TableSetColumnIndex(1);
                    if (std::string_view(v).rfind("Unknown", 0) == 0) ImGui::TextDisabled("%s", v);
                    else ImGui::TextUnformatted(v);
                };
                char buf[128];
                const auto* r = active_rec;
                row("Normal n=(nx,nz)", r ? fmt_opt_vec2(r->normal_x, r->normal_z, buf, sizeof(buf)) : "Unknown (tick not sampled)");
                row("Closing speed (m/s)", r ? fmt_opt(r->closing, buf, sizeof(buf)) : "Unknown (tick not sampled)");
                row("Normal impulse Jn", r ? fmt_opt(r->jn, buf, sizeof(buf)) : "Unknown (tick not sampled)");
                row("Tangent impulse Jt", r ? fmt_opt(r->jt, buf, sizeof(buf)) : "Unknown (tick not sampled)");
                row("Position push (m)", r ? fmt_opt(r->push, buf, sizeof(buf)) : "Unknown (tick not sampled)");
                if (r && r->rider_speed.has_value()) {
                    std::snprintf(buf, sizeof(buf), "%.6g m/s (%.3f km/h)", *r->rider_speed, *r->rider_speed * 3.6);
                    row("Rider speed", buf);
                } else {
                    row("Rider speed", r ? "Unknown (not sampled)" : "Unknown (tick not sampled)");
                }
                row("Lateral speed (m/s)", r ? fmt_opt(r->lateral_speed, buf, sizeof(buf)) : "Unknown (tick not sampled)");
                row("Other vel (vx,vz)", r ? fmt_opt_vec2(r->other_vx, r->other_vz, buf, sizeof(buf)) : "Unknown (tick not sampled)");
                row("Recovery offset (m)", r ? fmt_opt_vec2(r->offset_x, r->offset_z, buf, sizeof(buf)) : "Unknown (tick not sampled)");
                row("Yaw (rad)", r ? fmt_opt(r->yaw, buf, sizeof(buf)) : "Unknown (tick not sampled)");
                row("Spin (rad/s)", r ? fmt_opt(r->spin, buf, sizeof(buf)) : "Unknown (tick not sampled)");
                row("Steer", r ? fmt_opt(r->steer, buf, sizeof(buf)) : "Unknown (tick not sampled)");
                row("Gas / Brake", (r && r->gas && r->brake) ? fmt_opt_vec2(r->gas, r->brake, buf, sizeof(buf)) : "Unknown (not sampled)");
                row("Traffic reason", (r && r->reason) ? r->reason->c_str() : "Unknown (not sampled)");
                row("Waiting for ID", r ? fmt_opt_int(r->waiting_for, buf, sizeof(buf)) : "Unknown (tick not sampled)");
                row("EXIT clearance (m)", r ? fmt_opt(r->exit_clearance, buf, sizeof(buf)) : "Unknown (tick not sampled)");
                row("EXIT speed (m/s)", r ? fmt_opt(r->exit_speed, buf, sizeof(buf)) : "Unknown (tick not sampled)");
                row("EXIT impacts", r ? fmt_opt_int(r->exit_impacts, buf, sizeof(buf)) : "Unknown (tick not sampled)");
                ImGui::EndTable();
            }

            ImGui::Spacing();
            ImGui::TextUnformatted("2D Contact Normal");
            draw_normal_diagram(active_rec);
            ImGui::SameLine();
            ImGui::BeginGroup();
            ImGui::TextUnformatted("Raw Log Line:");
            ImGui::PushTextWrapPos(ImGui::GetCursorPos().x + 330.0f);
            if (active_rec) ImGui::TextWrapped("%s", active_rec->raw_line.c_str());
            else ImGui::TextDisabled("(no event line at tick %d)", current_tick);
            ImGui::PopTextWrapPos();
            ImGui::EndGroup();

            ImGui::TableSetColumnIndex(1);
            draw_series_chart("Normal Impulse Jn (breaks on gaps)", session, visible_indices, current_tick,
                [](const forzero_lab::DiagRecord& rec) { return rec.jn; }, IM_COL32(255, 110, 90, 255));
            draw_series_chart("Tangent Impulse Jt", session, visible_indices, current_tick,
                [](const forzero_lab::DiagRecord& rec) { return rec.jt; }, IM_COL32(115, 185, 255, 255));
            draw_series_chart("Position Correction push (m)", session, visible_indices, current_tick,
                [](const forzero_lab::DiagRecord& rec) { return rec.push; }, IM_COL32(245, 195, 75, 255));
            draw_series_chart("Rider Speed (m/s)", session, visible_indices, current_tick,
                [](const forzero_lab::DiagRecord& rec) { return rec.rider_speed; }, IM_COL32(95, 230, 145, 255));
            draw_series_chart("Recovery |offset| (m)", session, visible_indices, current_tick,
                [](const forzero_lab::DiagRecord& rec) -> std::optional<double> {
                    if (!rec.offset_x || !rec.offset_z) return std::nullopt;
                    return std::hypot(*rec.offset_x, *rec.offset_z);
                }, IM_COL32(205, 140, 255, 255));

            ImGui::EndTable();
        }

        ImGui::End();
        ImGui::Render();
        ImDrawData* draw_data = ImGui::GetDrawData();

        const bool want_capture = !screenshot_path.empty() &&
            ((exit_after_frames > 0 && frame == exit_after_frames - 1) || (exit_after_frames <= 0 && frame == 3));
        if (want_capture) {
            const bool ok = capture_frame_bmp(device, window, sw_fmt, draw_data, screenshot_path);
            std::cout << "[CAPTURE] " << (ok ? "OK" : "FAIL") << " -> " << screenshot_path << "\n";
            if (!ok) return 1;
        } else {
            SDL_GPUCommandBuffer* cmd = SDL_AcquireGPUCommandBuffer(device);
            if (cmd) {
                SDL_GPUTexture* swapchain = nullptr;
                Uint32 sw_w = 0, sw_h = 0;
                if (SDL_WaitAndAcquireGPUSwapchainTexture(cmd, window, &swapchain, &sw_w, &sw_h) && swapchain) {
                    ImGui_ImplSDLGPU3_PrepareDrawData(draw_data, cmd);
                    SDL_GPUColorTargetInfo ct{};
                    ct.texture = swapchain;
                    ct.clear_color = {0.06f, 0.08f, 0.11f, 1.0f};
                    ct.load_op = SDL_GPU_LOADOP_CLEAR;
                    ct.store_op = SDL_GPU_STOREOP_STORE;
                    SDL_GPURenderPass* pass = SDL_BeginGPURenderPass(cmd, &ct, 1, nullptr);
                    ImGui_ImplSDLGPU3_RenderDrawData(draw_data, cmd, pass);
                    SDL_EndGPURenderPass(pass);
                    SDL_SubmitGPUCommandBuffer(cmd);
                } else {
                    SDL_CancelGPUCommandBuffer(cmd);
                }
            }
        }

        ++frame;
        if (exit_after_frames > 0 && frame >= exit_after_frames) running = false;
    }

    int exit_code = 0;
    if (verify_mode) {
        const bool all_ok = saw_pause_toggle && paused_after_click && saw_drag_seek && saw_next_step && saw_resize;
        fs::create_directories(fs::path(verify_json_path).parent_path());
        std::ofstream ofs(verify_json_path, std::ios::trunc);
        ofs << "{\n"
            << "  \"task\": \"ENGINE-02\",\n"
            << "  \"log_path\": \"" << json_escape(log_path) << "\",\n"
            << "  \"imgui_version\": \"" << IMGUI_VERSION << "\",\n"
            << "  \"sdl_version\": \"" << SDL_MAJOR_VERSION << "." << SDL_MINOR_VERSION << "." << SDL_MICRO_VERSION << "\",\n"
            << "  \"gpu_driver\": \"" << json_escape(SDL_GetGPUDeviceDriver(device)) << "\",\n"
            << "  \"frames_rendered\": " << frame << ",\n"
            << "  \"want_capture_mouse_observed\": " << (saw_want_capture_mouse ? "true" : "false") << ",\n"
            << "  \"space_toggled_play\": " << (saw_pause_toggle ? "true" : "false") << ",\n"
            << "  \"paused_after_space\": " << (paused_after_space ? "true" : "false") << ",\n"
            << "  \"click_pause_button_paused\": " << (paused_after_click ? "true" : "false") << ",\n"
            << "  \"timeline_drag_changed_tick\": " << (saw_drag_seek ? "true" : "false") << ",\n"
            << "  \"tick_before_drag\": " << tick_before_drag << ",\n"
            << "  \"tick_after_drag\": " << tick_after_drag << ",\n"
            << "  \"next_button_changed_tick\": " << (saw_next_step ? "true" : "false") << ",\n"
            << "  \"tick_after_next\": " << tick_after_next << ",\n"
            << "  \"window_resize_observed\": " << (saw_resize ? "true" : "false") << ",\n"
            << "  \"resized_width\": " << resized_w << ",\n"
            << "  \"resized_height\": " << resized_h << ",\n"
            << "  \"passed\": " << (all_ok ? "true" : "false") << "\n"
            << "}\n";
        std::cout << "[INTERACTIONS] " << (all_ok ? "PASS" : "FAIL")
                  << " space=" << saw_pause_toggle
                  << " click_pause=" << paused_after_click
                  << " drag=" << saw_drag_seek << "(" << tick_before_drag << "->" << tick_after_drag << ")"
                  << " next=" << saw_next_step << "(->" << tick_after_next << ")"
                  << " resize=" << saw_resize << "(" << resized_w << "x" << resized_h << ")\n";
        if (!all_ok) exit_code = 1;
    }

    ImGui_ImplSDLGPU3_Shutdown();
    ImGui_ImplSDL3_Shutdown();
    ImGui::DestroyContext();
    SDL_ReleaseWindowFromGPUDevice(device, window);
    SDL_DestroyGPUDevice(device);
    SDL_DestroyWindow(window);
    SDL_Quit();
    return exit_code;
}
