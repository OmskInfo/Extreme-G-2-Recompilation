//
// RT64-backed RendererContext for the XG2 recomp.
//
// Replaces the hand-rolled F3DEX2->OpenGL renderer (gfx_gl.cpp) with RT64, the hardware-accurate
// N64 RDP renderer used by the recomp ecosystem. RT64 interprets the F3DEX2 display list itself
// (full combiner/blender), so it slots directly into the recomp's send_dl/update_screen hooks.
//
// This build is Vulkan-only (RT64's D3D12 backend is unbuildable under MinGW; see RT64 patches).
//
// NOTE: full <Windows.h> (no WIN32_LEAN_AND_MEAN) so the COM base interfaces (IUnknown, IStream)
// dxcapi.h inherits from are declared. Must precede renderer_context.hpp (which would set LEAN).
#include <Windows.h>
#include <unknwn.h>
#include <objidl.h>

#include <memory>
#include <cstdio>
#include <cstring>
#include <chrono>
#include <cmath>
#include <vector>
#include <set>
#include <functional>

#include "ultramodern/renderer_context.hpp"
#include "ultramodern/ultra64.h"

// RT64
#include "hle/rt64_application.h"
#include "gui/rt64_camera_controller.h"

namespace umr = ultramodern::renderer;

extern "C" long xg2_get_swapcount();   // true displayed-frame count (defined in events.cpp) for the FPS counter
extern "C" void xg2_camera_tuning_get(float*, float*, int*, float*, float*, float*, float*, float*);
extern "C" void xg2_spectator_set_active(int);

namespace {

constexpr int N64W = 320, N64H = 240, SCALE = 3;
// Widescreen: keep the N64's vertical resolution*SCALE (unchanged, so 2D/HUD vertical placement is
// stable) but widen the window to 16:9 -- RT64's AspectRatio::Expand (set below) then widens the 3D
// camera FOV to match the actual window/swapchain aspect automatically, every frame. XG2_WIDE=0 to
// get the original 4:3 window back.
constexpr int WIN_H = N64H * SCALE;                        // 720
constexpr int WIN_W_43 = N64W * SCALE;                      // 960 (original 4:3)
constexpr int WIN_W_169 = WIN_H * 16 / 9;                   // 1280 (16:9)

// Shadow for VI_STATUS handed to RT64 (see constructor comment: VI gamma boost masked by default).
uint32_t vi_status_shadow_ = 0;

LRESULT CALLBACK RT64WndProc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_CLOSE) { PostQuitMessage(0); return 0; }
    return DefWindowProcA(h, m, w, l);
}

// Force the game window to the foreground. Windows BLOCKS SetForegroundWindow from a background process
// (the launching terminal/VSCode owns the foreground lock), so a plain call is silently ignored and the
// window opens hidden behind VSCode. Work around it: clear the lock timeout, attach to the current
// foreground thread's input queue so we're allowed to set focus, and briefly toggle HWND_TOPMOST. This
// must be RETRIED after the message loop is running (a single call at creation loses the race), so it's
// also invoked from the first few update_screen presents.
void force_window_foreground(HWND hwnd) {
    if (!hwnd) return;
    SystemParametersInfoA(SPI_SETFOREGROUNDLOCKTIMEOUT, 0, (PVOID)0, SPIF_SENDCHANGE);
    // Ensure the window is actually shown in a normal (un-minimized) state -- if it ended up minimized it
    // only shows on the taskbar with no visible window. SW_RESTORE un-minimizes; SW_SHOWNORMAL displays.
    ShowWindow(hwnd, IsIconic(hwnd) ? SW_RESTORE : SW_SHOWNORMAL);
    HWND fg = GetForegroundWindow();
    DWORD fgTid = fg ? GetWindowThreadProcessId(fg, nullptr) : 0;
    DWORD myTid = GetCurrentThreadId();
    if (fgTid && fgTid != myTid) AttachThreadInput(fgTid, myTid, TRUE);
    SetWindowPos(hwnd, HWND_TOPMOST,   0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
    SetWindowPos(hwnd, HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_SHOWWINDOW);
    BringWindowToTop(hwnd);
    SetForegroundWindow(hwnd);
    SetActiveWindow(hwnd);
    SetFocus(hwnd);
    if (fgTid && fgTid != myTid) AttachThreadInput(fgTid, myTid, FALSE);
}

HWND create_rt64_window() {
    WNDCLASSA wc{};
    wc.lpfnWndProc = RT64WndProc;
    wc.hInstance = GetModuleHandleA(nullptr);
    wc.lpszClassName = "XG2RT64";
    wc.hCursor = LoadCursor(nullptr, IDC_ARROW);
    RegisterClassA(&wc);
    // WIP: widescreen shows correct centered 4:3 content but garbage/smeared pixels in the newly
    // exposed side bands -- the 3D camera FOV isn't actually widening (present/blit stretches the
    // narrow render instead of RT64 drawing genuinely wider geometry). Opt-in only until fixed.
    bool wide = getenv("XG2_WIDE") != nullptr && getenv("XG2_WIDE")[0] != '0';
    RECT r{0, 0, wide ? WIN_W_169 : WIN_W_43, WIN_H};
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    HWND hwnd = CreateWindowA("XG2RT64", "OpenXG2 (RT64)", WS_OVERLAPPEDWINDOW | WS_VISIBLE,
                              CW_USEDEFAULT, CW_USEDEFAULT, r.right - r.left, r.bottom - r.top,
                              nullptr, nullptr, wc.hInstance, nullptr);
    force_window_foreground(hwnd);   // pull to front (also retried from early update_screen presents)
    return hwnd;
}

LRESULT CALLBACK spectator_wndproc(HWND h, UINT m, WPARAM w, LPARAM l) {
    if (m == WM_CLOSE) { ShowWindow(h, SW_HIDE); return 0; }
    return DefWindowProcA(h, m, w, l);
}

HWND create_spectator_window() {
    WNDCLASSA wc{}; wc.lpfnWndProc = spectator_wndproc; wc.hInstance = GetModuleHandleA(nullptr);
    wc.lpszClassName = "XG2Spectator"; wc.hCursor = LoadCursor(nullptr, IDC_ARROW); RegisterClassA(&wc);
    RECT r{0, 0, 640, 480}; AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    return CreateWindowA("XG2Spectator", "OpenXG2 Spectator (F10)", WS_OVERLAPPEDWINDOW,
                         CW_USEDEFAULT, CW_USEDEFAULT, r.right-r.left, r.bottom-r.top,
                         nullptr, nullptr, wc.hInstance, nullptr);
}

// Backing storage for the MI/DPC registers RT64's Core points at. (HLE display lists don't run on
// the RSP/RDP, so these are mostly inert; RT64 only really consumes the VI regs for scanout.)
struct Regs {
    uint32_t mi_intr = 0;
    uint32_t dpc[8] = {0};
};

void noop_check_interrupts() {}

class RT64Context : public umr::RendererContext {
public:
    explicit RT64Context(uint8_t* rdram) : rdram_(rdram) {
        hwnd_ = create_rt64_window();

        RT64::Application::Core core{};
        core.window = hwnd_;
        core.HEADER = rdram;   // ROM header is copied to the start of RDRAM at boot
        core.RDRAM = rdram;
        core.DMEM = dmem_;
        core.IMEM = imem_;
        core.MI_INTR_REG = &regs_.mi_intr;
        core.DPC_START_REG = &regs_.dpc[0];
        core.DPC_END_REG = &regs_.dpc[1];
        core.DPC_CURRENT_REG = &regs_.dpc[2];
        core.DPC_STATUS_REG = &regs_.dpc[3];
        core.DPC_CLOCK_REG = &regs_.dpc[4];
        core.DPC_BUFBUSY_REG = &regs_.dpc[5];
        core.DPC_PIPEBUSY_REG = &regs_.dpc[6];
        core.DPC_TMEM_REG = &regs_.dpc[7];

        // Point the VI registers at ultramodern's tracked VI state (updated on each VI swap).
        // VI_STATUS goes through a shadow (refreshed each update_screen) so we can mask the VI
        // GAMMA boost: XG2 sets gammaEnable (bit 0x08) and RT64 faithfully applies pow(c, 1/2.2)
        // to the final image -- correct for a CRT over composite, but washed-out/pale on a modern
        // display (root cause of the "env too bright" report; Rice/glide64/GLideN64 all skip VI
        // gamma, which is the look players know). Default: masked. XG2_VIGAMMA=1 restores the
        // faithful CRT-style boost.
        umr::ViRegs* vi = umr::get_vi_regs();
        core.VI_STATUS_REG = &vi_status_shadow_;
        core.VI_ORIGIN_REG = &vi->VI_ORIGIN_REG;
        core.VI_WIDTH_REG = &vi->VI_WIDTH_REG;
        core.VI_INTR_REG = &vi->VI_INTR_REG;
        core.VI_V_CURRENT_LINE_REG = &vi->VI_V_CURRENT_LINE_REG;
        core.VI_TIMING_REG = &vi->VI_TIMING_REG;
        core.VI_V_SYNC_REG = &vi->VI_V_SYNC_REG;
        core.VI_H_SYNC_REG = &vi->VI_H_SYNC_REG;
        core.VI_LEAP_REG = &vi->VI_LEAP_REG;
        core.VI_H_START_REG = &vi->VI_H_START_REG;
        core.VI_V_START_REG = &vi->VI_V_START_REG;
        core.VI_V_BURST_REG = &vi->VI_V_BURST_REG;
        core.VI_X_SCALE_REG = &vi->VI_X_SCALE_REG;
        core.VI_Y_SCALE_REG = &vi->VI_Y_SCALE_REG;
        core.checkInterrupts = noop_check_interrupts;

        RT64::ApplicationConfiguration appCfg;
        appCfg.useConfigurationFile = false;
        appCfg.detectDataPath = true;

        app_ = std::make_unique<RT64::Application>(core, appCfg);
        // Force Vulkan (this build excludes the D3D12 backend). Set before setup() resolves the API.
        app_->userConfig.graphicsAPI = RT64::UserConfiguration::GraphicsAPI::Vulkan;
        // Keep RT64's Dear ImGui inspector available on demand (F1). It is not
        // created or rendered during normal play, so the race keeps its normal
        // frame rate until the tuning panel is explicitly opened.
        app_->userConfig.developerMode = true;
        // WIDESCREEN: Expand derives the 3D camera's aspect/FOV from the actual swapchain (window) size
        // every frame (RT64/src/hle/rt64_workload_queue.cpp threadConfigurationUpdate) -- widens the
        // camera to fill a 16:9 window instead of pillarboxing the native 4:3 render. 2D/HUD elements
        // are handled separately by Upscale2D; ScaledOnly keeps HUD-anchored sprites pinned rather than
        // stretching them across the new width (ImGui-style pinned UI, not stretched).
        if (getenv("XG2_WIDE") != nullptr && getenv("XG2_WIDE")[0] != '0') {
            app_->userConfig.aspectRatio = RT64::UserConfiguration::AspectRatio::Expand;
            app_->userConfig.upscale2D = RT64::UserConfiguration::Upscale2D::ScaledOnly;
        }
        // FRAME PACING: keep RefreshRate::Original (native 30fps, NO interpolation). Display mode
        // interpolates 30->60 but our integration lacks clean motion data -> ghosting. We want clean,
        // vsync-locked 30fps (like PJ64), so no interpolation; the smoothness comes from the swapchain
        // present mode being vsync-paced to the display. (XG2_HIRATE opts back into interpolation.)
        if (getenv("XG2_HIRATE") != nullptr) {
            app_->userConfig.refreshRate = RT64::UserConfiguration::RefreshRate::Display;
            app_->userConfig.refreshRateTarget = 60;
        }

        RT64::Application::SetupResult res = app_->setup(GetCurrentThreadId());
        ok_ = (res == RT64::Application::SetupResult::Success);
        printf("[rt64] setup result=%d ok=%d hwnd=%p\n", (int)res, (int)ok_, (void*)hwnd_);
        fflush(stdout);

        spectator_hwnd_ = create_spectator_window();
        if (spectator_hwnd_) {
            RT64::Application::Core sc = core;
            sc.window = spectator_hwnd_;
            sc.MI_INTR_REG = &spectator_regs_.mi_intr;
            sc.DPC_START_REG = &spectator_regs_.dpc[0]; sc.DPC_END_REG = &spectator_regs_.dpc[1];
            sc.DPC_CURRENT_REG = &spectator_regs_.dpc[2]; sc.DPC_STATUS_REG = &spectator_regs_.dpc[3];
            sc.DPC_CLOCK_REG = &spectator_regs_.dpc[4]; sc.DPC_BUFBUSY_REG = &spectator_regs_.dpc[5];
            sc.DPC_PIPEBUSY_REG = &spectator_regs_.dpc[6]; sc.DPC_TMEM_REG = &spectator_regs_.dpc[7];
            RT64::ApplicationConfiguration cfg;
            cfg.useConfigurationFile = false; cfg.detectDataPath = true;
            spectator_app_ = std::make_unique<RT64::Application>(sc, cfg);
            spectator_app_->userConfig.graphicsAPI = RT64::UserConfiguration::GraphicsAPI::Vulkan;
            spectator_app_->userConfig.developerMode = false;
            auto sr = spectator_app_->setup(GetCurrentThreadId());
            spectator_ready_ = sr == RT64::Application::SetupResult::Success;
            ShowWindow(spectator_hwnd_, SW_HIDE);
            printf("[spectator] setup=%d ready=%d hwnd=%p (F10 toggles)\n", (int)sr, (int)spectator_ready_, (void*)spectator_hwnd_);
            fflush(stdout);
        }
    }

    bool valid() override { return ok_; }
    bool update_config(const umr::GraphicsConfig&, const umr::GraphicsConfig&) override { return true; }
    void enable_instant_present() override {}

    void send_dl(const OSTask* task) override {
        if (!ok_ || task == nullptr) return;
        long n = ++dl_count_;
        // DL-SUBMIT RATE: how many display lists the game submits per REAL second. If VI is 60/s but
        // this is ~15/s, the game renders at 15fps (presenting the same buffer 4x) -> "feels like 15".
        {
            static auto t0 = std::chrono::steady_clock::now();
            static long n0 = 0;
            auto now = std::chrono::steady_clock::now();
            double dt = std::chrono::duration<double>(now - t0).count();
            if (dt >= 1.0) { printf("[dl-rate] %.1f DL/s submitted\n", (n - n0) / dt); fflush(stdout); t0 = now; n0 = n; }
        }
        // Histogram the DL tree (DFS with visited-set + budget). This is EXPENSIVE (per-frame tree
        // walk + std::set allocs) and causes choppy frame rate, so it's a DIAGNOSTIC gated behind
        // XG2_DLHIST (default OFF = smooth). It only informs debugging, not rendering.
        static bool dlhist = getenv("XG2_DLHIST") != nullptr;
        bool periodic = (n <= 3 || n % 120 == 0);
        if (dlhist) {
            // DL command histogram: DFS the DL tree (following G_DL 0xDE calls/branches, visited-set +
            // budget so cycles/garbage don't loop). Counts what the game is actually SUBMITTING this
            // frame -> tells us if the track's 3D geometry+textures are there (camera hides them) or
            // genuinely absent. tris = G_TRI1(0x05)/G_TRI2(0x06); vtx = G_VTX(0x01); tex = G_SETTIMG(0xFD).
            long tris = 0, vtx = 0, tex = 0, mtx = 0, cmds = 0;
            uint32_t cimg = 0;                                  // last G_SETCIMG target (the framebuffer drawn to)
            uint32_t seg[16] = {0};                              // F3DEX2 segment table (gsSPSegment)
            auto resolve = [&](uint32_t a){ return (seg[(a >> 24) & 0xF] + (a & 0xFFFFFF)) & 0x1FFFFFFF; };
            // recursive DL walk with segment resolution + visited-set + budget
            std::set<uint32_t> seen;
            std::function<void(uint32_t)> walk = [&](uint32_t p){
                if (p >= 0x800000u || !seen.insert(p).second) return;
                for (; p + 8 <= 0x800000u && cmds < 400000; p += 8) {
                    cmds++;
                    uint32_t w0 = __builtin_bswap32(*(uint32_t*)(rdram_ + p));
                    uint32_t w1 = __builtin_bswap32(*(uint32_t*)(rdram_ + p + 4));
                    uint8_t op = w0 >> 24;
                    if (op == 0x01) vtx++;
                    else if (op == 0x05 || op == 0x06) tris++;
                    else if (op == 0xFD) tex++;
                    else if (op == 0xFF) cimg = resolve(w1);    // G_SETCIMG: color image (draw target)
                    else if (op == 0xDA) mtx++;
                    else if (op == 0xDB) {                       // G_MOVEWORD: track gsSPSegment
                        if (((w0 >> 16) & 0xFF) == 0x06) { uint32_t s = (w0 & 0xFFFF) / 4; if (s < 16) seg[s] = w1 & 0x1FFFFFFF; }
                    } else if (op == 0xDE) {                     // G_DL: call(push) / branch(nopush)
                        uint32_t t = resolve(w1);
                        bool nopush = (w0 >> 16) & 0x01;
                        if (t < 0x800000u) { walk(t); if (nopush) return; }
                    } else if (op == 0xDF) return;               // G_ENDDL
                }
            };
            seg[0] = 0;
            walk((uint32_t)task->t.data_ptr & 0x1FFFFFFF);
            uint32_t vo = umr::get_vi_regs()->VI_ORIGIN_REG;
            if (vo >= 0x1000u) last_scene_origin_ = vo;   // latch the game's true framebuffer origin
            if (periodic || tris > 50 || mtx > 0) {
                printf("[dlhist] #%ld data=%08X VI_ORIGIN=%08X cimg=%08X cmds=%ld tris=%ld vtx=%ld tex=%ld mtx=%ld\n",
                       n, (uint32_t)task->t.data_ptr, umr::get_vi_regs()->VI_ORIGIN_REG, cimg, cmds, tris, vtx, tex, mtx);
                fflush(stdout);
            }
        }
        // ALWAYS latch the game's true framebuffer origin (cheap VI read; update_screen needs it to
        // present the real scene buffer instead of the garbage 0x400 it reads during retrace).
        { uint32_t vo = umr::get_vi_regs()->VI_ORIGIN_REG; if (vo >= 0x1000u) last_scene_origin_ = vo; }
        // Tell RT64 which microcode this task uses (auto-detected from RDRAM), then run the DL.
        app_->interpreter->loadUCodeGBI((uint32_t)task->t.ucode, (uint32_t)task->t.ucode_data, true);
        // Time the RT64 DL processing: if this is >16ms, RT64/Vulkan is the bottleneck capping fps.
        auto _t0 = std::chrono::steady_clock::now();
        app_->processDisplayLists(rdram_, (uint32_t)task->t.data_ptr & 0x1FFFFFFF, 0, true);
        update_spectator_camera();
        if (spectator_ready_ && spectator_visible_) {
            spectator_app_->interpreter->loadUCodeGBI((uint32_t)task->t.ucode, (uint32_t)task->t.ucode_data, true);
            spectator_app_->processDisplayLists(rdram_, (uint32_t)task->t.data_ptr & 0x1FFFFFFF, 0, true);
            apply_spectator_projection();
        }
        {
            double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - _t0).count();
            static double acc = 0; static int cnt = 0; static double mx = 0;
            acc += ms; cnt++; if (ms > mx) mx = ms;
            static auto pt = std::chrono::steady_clock::now();
            if (std::chrono::duration<double>(std::chrono::steady_clock::now() - pt).count() >= 1.0) {
                printf("[dl-time] avg=%.1fms max=%.1fms over %d DLs (processDisplayLists)\n", acc/cnt, mx, cnt);
                fflush(stdout); acc = 0; cnt = 0; mx = 0; pt = std::chrono::steady_clock::now();
            }
        }
    }

    void update_screen() override {
        if (!ok_) return;
        bool f10 = (GetAsyncKeyState(VK_F10) & 0x8000) != 0;
        if (f10 && !spectator_prev_f10_) {
            spectator_visible_ = !spectator_visible_;
            xg2_spectator_set_active(spectator_visible_ ? 1 : 0);
            if (spectator_hwnd_) {
                ShowWindow(spectator_hwnd_, spectator_visible_ ? SW_SHOW : SW_HIDE);
                spectator_mouse_look_ = false;
                if (spectator_visible_) spectator_initialized_ = false;
                if (spectator_visible_) SetForegroundWindow(spectator_hwnd_);
            }
        }
        spectator_prev_f10_ = f10;
        long n = ++screen_count_;
        // VI-rate probe: this is called once per ScreenUpdateAction (once per VI retrace), so its
        // wall-clock rate == the emulated VI rate. If this is ~60/s but the game's D_80091E74 races,
        // the game loop isn't VI-synced; if this is ~300/s the VI throttle itself is broken.
        {
            static auto t0 = std::chrono::steady_clock::now();
            static long n0 = 0, s0 = 0;
            auto now = std::chrono::steady_clock::now();
            double dt = std::chrono::duration<double>(now - t0).count();
            if (dt >= 1.0) {
                long swaps = xg2_get_swapcount();
                double vifps = (n - n0) / dt;                        // display/VI rate (~60)
                double gamefps = (swaps - s0) / dt;                  // TRUE displayed fps (buffer swaps)
                printf("[vi-rate] %.1f VI/s, game %.1f fps\n", vifps, gamefps);
                fflush(stdout);
                // ON-SCREEN FPS COUNTER in the window title (game render fps + display refresh rate).
                if (hwnd_) {
                    char title[128];
                    snprintf(title, sizeof title, "OpenXG2 (RT64)  -  %.0f fps  (display %.0f Hz)", gamefps, vifps);
                    SetWindowTextA(hwnd_, title);
                }
                t0 = now; n0 = n; s0 = swaps;
            }
        }
        umr::ViRegs* vi = umr::get_vi_regs();
        // Refresh the VI_STATUS shadow RT64 reads; mask the VI gamma boost (bit 0x08) unless
        // XG2_VIGAMMA=1 (see constructor comment -- fixes the washed-out/pale scene).
        static bool keepGamma = getenv("XG2_VIGAMMA") != nullptr && getenv("XG2_VIGAMMA")[0] == '1';
        vi_status_shadow_ = keepGamma ? vi->VI_STATUS_REG : (vi->VI_STATUS_REG & ~0x08u);
        if (n <= 12 || n % 120 == 0) {
            printf("[rt64] update_screen #%ld VI_ORIGIN=%08X VI_WIDTH=%08X VI_STATUS=%08X (fed %08X)\n",
                   n, vi->VI_ORIGIN_REG, vi->VI_WIDTH_REG, vi->VI_STATUS_REG, vi_status_shadow_);
            fflush(stdout);
        }
        // Retry the foreground grab on the first ~1s of presents: the creation-time call often loses the
        // race with VSCode (no message pump yet), so pull the window to the front here now that it's live.
        if (n <= 5 || n == 15 || n == 45) force_window_foreground(hwnd_);
        MSG msg;
        while (PeekMessageA(&msg, nullptr, 0, 0, PM_REMOVE)) {
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        // Don't ask RT64 to scan out until the game has a valid framebuffer + width, otherwise it
        // tries to build a 0-sized render target and crashes (null color texture in clearColorTarget).
        // VI_ORIGIN_REG reads a garbage-LOW 0x400 (1KB into RDRAM) while the game's real framebuffers
        // are 0x25C00/0x400000/0x496000. In the MENUS this was intermittent (skip it, keep the last
        // good frame). But IN THE RACE it's stuck at 0x400 EVERY frame -> skipping means the race is
        // never presented (black). The game still renders the race DL to a real target (RT64 has a
        // 0x25C00 framebuffer), so instead of skipping, SUBSTITUTE the last-good origin and present --
        // that scans out the real rendered race frame instead of the garbage 0x400 buffer.
        if ((vi->VI_WIDTH_REG & 0xFFF) == 0) return;
        static uint32_t last_good_origin = 0;
        // FRAMERATE FIX: XG2 double-buffers between fb=0x400 (buffer A) and 0x25C00 (buffer B), swapping
        // 30/s. The old code treated 0x400 as garbage (< 0x1000) and substituted 0x25C00, so buffer A's
        // frames were never shown -> only 15 unique frames/s ("looks like 15"). 0x400 is a LEGIT buffer
        // (the game calls osViSwapBuffer(0x400)), so present it as-is; RT64 renders to both targets.
        // Only truly-invalid origins (0) get substituted. (XG2_SUBST forces the old always-substitute.)
        static bool force_subst = getenv("XG2_SUBST") != nullptr;
        uint32_t lowthresh = force_subst ? 0x1000u : 0x400u;
        if (vi->VI_ORIGIN_REG >= lowthresh) {
            last_good_origin = vi->VI_ORIGIN_REG;
        } else {
            uint32_t sub = last_scene_origin_ ? last_scene_origin_ : last_good_origin;
            if (sub == 0) return;                              // no known-good buffer yet -> skip
            vi->VI_ORIGIN_REG = sub;                           // substitute the real framebuffer
        }
        if (n <= 12 || n % 120 == 0) {
            printf("[rt64] present origin=%08X (scene=%08X)\n", vi->VI_ORIGIN_REG, last_scene_origin_);
            fflush(stdout);
        }
        // Time updateScreen: if this blocks ~16ms it's vsync-locking the gfx thread (which also runs the
        // game's gfx tasks) -> serializes present+task -> halves framerate.
        auto _pt0 = std::chrono::steady_clock::now();
        app_->updateScreen();
        if (spectator_ready_ && spectator_visible_) spectator_app_->updateScreen();
        {
            double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - _pt0).count();
            static double acc = 0; static int cnt = 0; static double mx = 0;
            acc += ms; cnt++; if (ms > mx) mx = ms;
            static auto pt = std::chrono::steady_clock::now();
            if (std::chrono::duration<double>(std::chrono::steady_clock::now() - pt).count() >= 1.0) {
                printf("[present-time] avg=%.1fms max=%.1fms over %d presents\n", acc/cnt, mx, cnt);
                fflush(stdout); acc = 0; cnt = 0; mx = 0; pt = std::chrono::steady_clock::now();
            }
        }
    }

    void shutdown() override { if (app_) app_->end(); }
    uint32_t get_display_framerate() const override { return 60; }
    float get_resolution_scale() const override { return 1.0f; }

private:
    void update_spectator_camera() {
        if (!spectator_ready_) return;
        float floor = 110.0f, steep = 0.75f; int enabled = 1;
        float eye[3]{}, bike[3]{}, up[3]{}, local = 0.0f, world = 0.0f;
        xg2_camera_tuning_get(&floor, &steep, &enabled, eye, bike, up, &local, &world);
        bool bike_valid = std::isfinite(bike[0]) && std::isfinite(bike[1]) && std::isfinite(bike[2]) &&
                          (fabsf(bike[0]) > 100.0f || fabsf(bike[2]) > 100.0f);
        if (!spectator_initialized_ && bike_valid) {
            spectator_position_ = {bike[0], bike[1] + 110.0f, bike[2] + 260.0f};
            spectator_yaw_ = 0.0f;
            spectator_pitch_ = -0.18f;
            spectator_initialized_ = true;
        }
        if (spectator_visible_ && GetForegroundWindow() == spectator_hwnd_) {
            float cp = cosf(spectator_pitch_), sp = sinf(spectator_pitch_);
            hlslpp::float3 forward = {sinf(spectator_yaw_) * cp, sp, -cosf(spectator_yaw_) * cp};
            hlslpp::float3 right = {cosf(spectator_yaw_), 0.0f, sinf(spectator_yaw_)};
            float speed = (GetAsyncKeyState(VK_SHIFT) & 0x8000) ? 45.0f : 12.0f;
            if (GetAsyncKeyState(VK_NUMPAD8) & 0x8000) spectator_position_ += forward * speed;
            if (GetAsyncKeyState(VK_NUMPAD5) & 0x8000) spectator_position_ -= forward * speed;
            if (GetAsyncKeyState(VK_NUMPAD4) & 0x8000) spectator_position_ -= right * speed;
            if (GetAsyncKeyState(VK_NUMPAD6) & 0x8000) spectator_position_ += right * speed;
            if (GetAsyncKeyState(VK_NUMPAD7) & 0x8000) spectator_position_[1] -= speed;
            if (GetAsyncKeyState(VK_NUMPAD9) & 0x8000) spectator_position_[1] += speed;

            bool rmb = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
            if (GetForegroundWindow() == spectator_hwnd_ && rmb) {
                POINT p{}; GetCursorPos(&p); ScreenToClient(spectator_hwnd_, &p);
                RECT rc{}; GetClientRect(spectator_hwnd_, &rc);
                POINT center{(rc.right - rc.left) / 2, (rc.bottom - rc.top) / 2};
                if (spectator_mouse_look_) {
                    spectator_yaw_ += (p.x - center.x) * 0.004f;
                    spectator_pitch_ -= (p.y - center.y) * 0.004f;
                    if (spectator_pitch_ > 1.45f) spectator_pitch_ = 1.45f;
                    if (spectator_pitch_ < -1.45f) spectator_pitch_ = -1.45f;
                }
                ClientToScreen(spectator_hwnd_, &center); SetCursorPos(center.x, center.y);
                spectator_mouse_look_ = true;
            } else if (!rmb) {
                spectator_mouse_look_ = false;
            }
        }
        auto &cam = spectator_app_->state->debuggerInspector.camera;
        cam.enabled = true; cam.sceneIndex = 0;
        cam.projMatrix = app_->previousFrame.projMatrix;
        cam.nearPlane = app_->previousFrame.nearPlane; cam.farPlane = app_->previousFrame.farPlane;
        float cp = cosf(spectator_pitch_), sp = sinf(spectator_pitch_);
        hlslpp::float3 forward = {sinf(spectator_yaw_) * cp, sp, -cosf(spectator_yaw_) * cp};
        spectator_app_->state->cameraController.lookAtPerspective(cam, spectator_position_, spectator_position_ + forward * 1000.0f);
        static int spectator_log = 0;
        if (spectator_visible_ && (++spectator_log % 60) == 0) {
            printf("[spectator-cam] pos=(%.0f,%.0f,%.0f) bike=(%.0f,%.0f,%.0f) yaw=%.2f pitch=%.2f\n",
                   spectator_position_[0], spectator_position_[1], spectator_position_[2],
                   bike[0], bike[1], bike[2], spectator_yaw_, spectator_pitch_);
            fflush(stdout);
        }
    }

    void apply_spectator_projection() {
        if (!spectator_ready_ || !spectator_visible_) return;
        auto &state = *spectator_app_->state;
        if (state.lastWorkloadIndex >= spectator_app_->workloadQueue->workloads.size()) return;
        auto &workload = spectator_app_->workloadQueue->workloads[state.lastWorkloadIndex];
        for (auto &fb : workload.fbPairs) {
            for (auto &proj : fb.projections) {
                if (proj.type != RT64::Projection::Type::Perspective) continue;
                auto &cam = state.debuggerInspector.camera;
                if (proj.transformsIndex < workload.drawData.projTransforms.size())
                    cam.projMatrix = workload.drawData.projTransforms[proj.transformsIndex];
                cam.nearPlane = 1.0f; cam.farPlane = 100000.0f;
                workload.debuggerCamera = cam;
                return;
            }
        }
    }

    uint8_t* rdram_ = nullptr;
    HWND hwnd_ = nullptr;
    std::unique_ptr<RT64::Application> app_;
    Regs regs_{};
    HWND spectator_hwnd_ = nullptr;
    std::unique_ptr<RT64::Application> spectator_app_;
    Regs spectator_regs_{};
    bool spectator_ready_ = false;
    bool spectator_visible_ = false;
    bool spectator_prev_f10_ = false;
    bool spectator_initialized_ = false;
    bool spectator_mouse_look_ = false;
    float spectator_yaw_ = 0.0f;
    float spectator_pitch_ = -0.18f;
    hlslpp::float3 spectator_position_{};
    uint8_t dmem_[0x1000]{};
    uint8_t imem_[0x1000]{};
    bool ok_ = false;
    long dl_count_ = 0;
    long screen_count_ = 0;
    // Last real VI scanout origin seen at DL-submit time. send_dl sees the game's true framebuffer
    // origin (0x25C00 in-race) reliably every frame, whereas update_screen often samples the garbage
    // 0x400/0x0 that VI_ORIGIN_REG reads during retrace. update_screen substitutes this when it reads
    // a bogus low origin, so RT64 always scans out the buffer the race was actually rendered to.
    uint32_t last_scene_origin_ = 0;
};

} // namespace

std::unique_ptr<umr::RendererContext> create_rt64_context(uint8_t* rdram) {
    return std::make_unique<RT64Context>(rdram);
}
