#include <cmath>
#include <cstdio>

#include "recomp.h"
#include "librecomp/overlays.hpp"
#include "librecomp/addresses.hpp"
#include "banjo_config.h"
#include "recompinput/recompinput.h"
#include "recompui/recompui.h"
#include "recompui/renderer.h"
#include "banjo_sound.h"
#include "librecomp/helpers.hpp"
#include "../patches/input.h"
#include "../patches/graphics.h"
#include "../patches/sound.h"
#include "ultramodern/ultramodern.hpp"
#include "ultramodern/config.hpp"
#include "../lib/N64ModernRuntime/thirdparty/xxHash/xxh3.h"

#ifdef _WIN32
#include "SDL.h"
#else
#include "SDL2/SDL.h"
#endif

extern "C" void boot_osPiRawStartDma(uint8_t* rdram, recomp_context* ctx) {
    uint32_t direction = ctx->r4;
    uint32_t device_address = ctx->r5;
    gpr rdram_address = ctx->r6;
    uint32_t size = ctx->r7;

    assert(direction == 0); // Only reads

    // Complete the DMA synchronously (the game immediately waits until it's done anyways)
    recomp::do_rom_read(rdram, rdram_address, device_address + recomp::rom_base, size);
}

extern "C" void recomp_update_inputs(uint8_t* rdram, recomp_context* ctx) {
    recompinput::poll_inputs();
}

extern "C" void recomp_puts(uint8_t* rdram, recomp_context* ctx) {
    PTR(char) cur_str = _arg<0, PTR(char)>(rdram, ctx);
    u32 length = _arg<1, u32>(rdram, ctx);

    for (u32 i = 0; i < length; i++) {
        fputc(MEM_B(i, (gpr)cur_str), stdout);
    }
}

extern "C" void recomp_exit(uint8_t* rdram, recomp_context* ctx) {
    ultramodern::quit();
}

extern "C" void recomp_error(uint8_t* rdram, recomp_context* ctx) {
    std::string str{};
    PTR(u8) str_ptr = _arg<0, PTR(u8)>(rdram, ctx);

    for (size_t i = 0; MEM_B(str_ptr, i) != '\x00'; i++) {
        str += (char)MEM_B(str_ptr, i);
    }

    recompui::message_box(str.c_str());
    assert(false);
    ultramodern::error_handling::quick_exit(__FILE__, __LINE__, __FUNCTION__);
}

extern "C" void recomp_get_gyro_deltas(uint8_t* rdram, recomp_context* ctx) {
    float* x_out = _arg<0, float*>(rdram, ctx);
    float* y_out = _arg<1, float*>(rdram, ctx);

    // TODO: use controller number
    recompinput::get_gyro_deltas(0, x_out, y_out);
}

extern "C" void recomp_get_mouse_deltas(uint8_t* rdram, recomp_context* ctx) {
    float* x_out = _arg<0, float*>(rdram, ctx);
    float* y_out = _arg<1, float*>(rdram, ctx);

    recompinput::get_mouse_deltas(x_out, y_out);
}

extern "C" void recomp_powf(uint8_t* rdram, recomp_context* ctx) {
    float a = _arg<0, float>(rdram, ctx);
    float b = ctx->f14.fl; //_arg<1, float>(rdram, ctx);

    _return(ctx, std::pow(a, b));
}

extern "C" void recomp_get_target_framerate(uint8_t* rdram, recomp_context* ctx) {
    int frame_divisor = _arg<0, u32>(rdram, ctx);

    _return(ctx, ultramodern::get_target_framerate(60 / frame_divisor));
}

extern "C" void recomp_get_window_resolution(uint8_t* rdram, recomp_context* ctx) {
    int width, height;
    recompui::get_window_size(width, height);

    gpr width_out = _arg<0, PTR(u32)>(rdram, ctx);
    gpr height_out = _arg<1, PTR(u32)>(rdram, ctx);

    MEM_W(0, width_out) = (u32)width;
    MEM_W(0, height_out) = (u32)height;
}

// Player assignment only makes sense with more than one controller. With one (or none), the
// multiplayer-capable modes stay in single-player mode, where every input device drives player 1,
// instead of opening the "assign players" dialog in the middle of the bike select.
static bool more_than_one_controller_connected() {
    int controllers = 0;
    for (int i = 0; i < SDL_NumJoysticks(); i++) {
        if (SDL_IsGameController(i)) {
            controllers++;
        }
    }
    return controllers > 1;
}

static void set_multiplayer_mode(size_t max_players) {
    if (!more_than_one_controller_connected()) {
        recompinput::players::set_single_player_mode(true);
        return;
    }
    recompinput::players::set_player_count_range(1, max_players);
    recompinput::players::set_single_player_mode(false);
}

extern "C" void recomp_set_multiplayer_max_two_players(uint8_t* rdram, recomp_context* ctx) {
    set_multiplayer_mode(2);
}

extern "C" void recomp_set_multiplayer_max_four_players(uint8_t* rdram, recomp_context* ctx) {
    set_multiplayer_mode(4);
}

// Cheats menu (General tab). Addresses are the game's own, matching the well-known GameShark codes.
static constexpr gpr cheat_flags_addr = (gpr)(int32_t)0x80095F6C;
static constexpr gpr p1_shield_addr = (gpr)(int32_t)0x801635F5;

// The game's progress data: 13 track records of 0x64 bytes from 0x801676E0 (12 tracks and the bonus
// track), each unlocked when the low byte of its first word is 1, then the circuit and bike words
// (Critical Mass, Meltdown, Roach, and Neon at 3).
static constexpr uint32_t track_records_addr = 0x801676E0;
static constexpr uint32_t track_record_size = 0x64;
static constexpr uint32_t track_record_count = 13;
static const std::pair<uint32_t, uint8_t> unlock_bytes[] = {
    {0x80167C0B, 1}, {0x80167C0F, 1}, {0x80167C13, 1}, {0x80167C17, 3},
};

static void unlock_byte(uint8_t* rdram, uint32_t addr, uint8_t value) {
    const gpr address = (gpr)(int32_t)addr;
    if (MEM_BU(0, address) < value) {
        MEM_BU(0, address) = value;
    }
}

// Only the bits a setting turned on are cleared again when it is turned off, so cheats entered by name
// keep working alongside the settings.
static uint32_t cheat_bits_set_by_settings = 0;

static void apply_cheat_flags(uint8_t* rdram) {
    uint32_t wanted = 0;
    for (const banjo::GameCheat& cheat : banjo::get_game_cheats()) {
        if (banjo::get_cheat_enabled(cheat.key)) {
            wanted |= 1u << cheat.bit;
        }
    }

    uint32_t flags = MEM_W(0, cheat_flags_addr);
    flags &= ~(cheat_bits_set_by_settings & ~wanted);
    flags |= wanted;
    MEM_W(0, cheat_flags_addr) = flags;
    cheat_bits_set_by_settings = wanted;
}

// Called every menu frame and when a game mode is chosen, the way a GameShark applies its codes.
extern "C" void extremeg_apply_mode_cheats(uint8_t* rdram, recomp_context* ctx) {
    apply_cheat_flags(rdram);

    if (banjo::get_cheat_enabled(banjo::configkeys::cheats::unlock_everything)) {
        static bool logged = false;
        if (!logged) {
            logged = true;
            fprintf(stderr, "[cheats] Unlock Everything applied (Critical Mass byte was %u)\n", MEM_BU(0, (gpr)(int32_t)0x80167C0B));
        }
        for (uint32_t i = 0; i < track_record_count; i++) {
            unlock_byte(rdram, track_records_addr + i * track_record_size + 3, 1);
        }
        for (const auto& [addr, value] : unlock_bytes) {
            unlock_byte(rdram, addr, value);
        }
    }
}

// Called every frame the race HUD is drawn.
extern "C" void extremeg_apply_race_cheats(uint8_t* rdram, recomp_context* ctx) {
    apply_cheat_flags(rdram);

    if (banjo::get_cheat_enabled(banjo::configkeys::cheats::infinite_shields)) {
        MEM_BU(0, p1_shield_addr) = 0xC8;
    }
}

extern "C" void recomp_set_singleplayer_mode(uint8_t* rdram, recomp_context* ctx) {
    recompinput::players::set_single_player_mode(true);
}

extern "C" void recomp_get_target_aspect_ratio(uint8_t* rdram, recomp_context* ctx) {
    ultramodern::renderer::GraphicsConfig graphics_config = ultramodern::renderer::get_graphics_config();
    float original = _arg<0, float>(rdram, ctx);
    int width, height;
    recompui::get_window_size(width, height);

    switch (graphics_config.ar_option) {
        case ultramodern::renderer::AspectRatio::Original:
        default:
            _return(ctx, original);
            return;
        case ultramodern::renderer::AspectRatio::Expand:
            _return(ctx, std::max(static_cast<float>(width) / height, original));
            return;
    }
}

extern "C" void recomp_get_cutscene_aspect_ratio(uint8_t *rdram, recomp_context *ctx) {
    float original = _arg<0, float>(rdram, ctx);
    int width, height;
    recompui::get_window_size(width, height);

    switch (banjo::get_cutscene_aspect_ratio_mode()) {
        case banjo::CutsceneAspectRatioMode::Original:
            _return(ctx, original);
            return;
        case banjo::CutsceneAspectRatioMode::Clamp16x9:
        default:
            _return(ctx, 16.0f / 9.0f);
            return;
        case banjo::CutsceneAspectRatioMode::Full:
            _return(ctx, std::max(static_cast<float>(width) / height, original));
            return;
    }
}

extern "C" void recomp_get_native_framerate_config(uint8_t *rdram, recomp_context *ctx) {
    switch (banjo::get_native_framerate_mode()) {
        case banjo::NativeFrameRateMode::_30_FPS:
            _return(ctx, 1);
            return;
        default:
        case banjo::NativeFrameRateMode::_60_FPS:
            _return(ctx, 2);
            return;
    }
}

// Retraces the main loop waits for between frames (func_8005566C at 0x80055C18): 2 is the original 30 fps.
extern "C" int32_t xg2_render_vi_threshold(void) {
    return (banjo::get_native_framerate_mode() == banjo::NativeFrameRateMode::_30_FPS) ? 2 : 1;
}

extern "C" void recomp_get_draw_distance_config(uint8_t *rdram, recomp_context *ctx) {
    switch (banjo::get_draw_distance_mode()) {
        case banjo::DrawDistanceMode::Original:
            _return(ctx, 1);
            return;
        case banjo::DrawDistanceMode::Extreme:
            _return(ctx, 2);
            return;
        default:
        case banjo::DrawDistanceMode::Extended:
            _return(ctx, 0);
            return;
    }
}

extern "C" void recomp_get_fog_distance_config(uint8_t *rdram, recomp_context *ctx) {
    switch (banjo::get_fog_distance_mode()) {
        case banjo::FogDistanceMode::Original:
            _return(ctx, 2);
            return;
        case banjo::FogDistanceMode::Extreme:
            _return(ctx, 1);
            return;
        default:
        case banjo::FogDistanceMode::Extended:
            _return(ctx, 0);
            return;
    }
}

extern "C" void recomp_get_bgm_volume(uint8_t* rdram, recomp_context* ctx) {
    _return(ctx, banjo::get_bgm_volume() / 100.0f);
}

extern "C" void recomp_get_sfx_volume(uint8_t* rdram, recomp_context* ctx) {
    _return(ctx, banjo::get_sfx_volume() / 100.0f);
}

extern "C" void recomp_get_analog_cam_sensitivity(uint8_t* rdram, recomp_context* ctx) {
    _return<uint32_t>(ctx, banjo::get_analog_cam_sensitivity());
}


extern "C" void recomp_time_us(uint8_t* rdram, recomp_context* ctx) {
    _return(ctx, static_cast<u32>(std::chrono::duration_cast<std::chrono::microseconds>(ultramodern::time_since_start()).count()));
}

extern "C" void recomp_load_overlays(uint8_t * rdram, recomp_context * ctx) {
    u32 rom = _arg<0, u32>(rdram, ctx);
    PTR(void) ram = _arg<1, PTR(void)>(rdram, ctx);
    u32 size = _arg<2, u32>(rdram, ctx);

    load_overlays(rom, ram, size);
}

extern "C" void recomp_high_precision_fb_enabled(uint8_t * rdram, recomp_context * ctx) {
    _return(ctx, static_cast<s32>(recompui::renderer::RT64HighPrecisionFBEnabled()));
}

extern "C" void recomp_get_resolution_scale(uint8_t* rdram, recomp_context* ctx) {
    _return(ctx, ultramodern::get_resolution_scale());
}

extern "C" void recomp_get_inverted_axes(uint8_t* rdram, recomp_context* ctx) {
    s32* x_out = _arg<0, s32*>(rdram, ctx);
    s32* y_out = _arg<1, s32*>(rdram, ctx);

    banjo::CameraInvertMode mode = banjo::get_camera_invert_mode();

    *x_out = (mode == banjo::CameraInvertMode::InvertX || mode == banjo::CameraInvertMode::InvertBoth);
    *y_out = (mode == banjo::CameraInvertMode::InvertY || mode == banjo::CameraInvertMode::InvertBoth);
}

extern "C" void recomp_get_analog_inverted_axes(uint8_t* rdram, recomp_context* ctx) {
    s32* x_out = _arg<0, s32*>(rdram, ctx);
    s32* y_out = _arg<1, s32*>(rdram, ctx);

    banjo::CameraInvertMode mode = banjo::get_third_person_camera_mode();

    *x_out = (mode == banjo::CameraInvertMode::InvertX || mode == banjo::CameraInvertMode::InvertBoth);
    *y_out = (mode == banjo::CameraInvertMode::InvertY || mode == banjo::CameraInvertMode::InvertBoth);
}

extern "C" void recomp_get_flying_and_swimming_inverted_axes(uint8_t* rdram, recomp_context* ctx) {
    s32* x_out = _arg<0, s32*>(rdram, ctx);
    s32* y_out = _arg<1, s32*>(rdram, ctx);

    banjo::CameraInvertMode mode = banjo::get_flying_and_swimming_invert_mode();

    *x_out = (mode == banjo::CameraInvertMode::InvertX || mode == banjo::CameraInvertMode::InvertBoth);
    *y_out = (mode == banjo::CameraInvertMode::InvertY || mode == banjo::CameraInvertMode::InvertBoth);
}

extern "C" void recomp_get_first_person_inverted_axes(uint8_t* rdram, recomp_context* ctx) {
    s32* x_out = _arg<0, s32*>(rdram, ctx);
    s32* y_out = _arg<1, s32*>(rdram, ctx);

    banjo::CameraInvertMode mode = banjo::get_first_person_invert_mode();

    *x_out = (mode == banjo::CameraInvertMode::InvertX || mode == banjo::CameraInvertMode::InvertBoth);
    *y_out = (mode == banjo::CameraInvertMode::InvertY || mode == banjo::CameraInvertMode::InvertBoth);
}

extern "C" void recomp_get_analog_cam_enabled(uint8_t* rdram, recomp_context* ctx) {
    _return<s32>(ctx, banjo::get_analog_cam_mode() == banjo::AnalogCamMode::On);
}

extern "C" void recomp_get_note_saving_enabled(uint8_t* rdram, recomp_context* ctx) {
    _return<s32>(
        ctx,
        banjo::get_note_saving_mode() == banjo::NoteSavingMode::OnlyNotes ||
        banjo::get_note_saving_mode() == banjo::NoteSavingMode::Both
    );
}

extern "C" void recomp_get_jinjo_saving_enabled(uint8_t* rdram, recomp_context* ctx) {
    _return<s32>(
        ctx,
        banjo::get_note_saving_mode() == banjo::NoteSavingMode::OnlyJinjos ||
        banjo::get_note_saving_mode() == banjo::NoteSavingMode::Both
    );
}

extern "C" void recomp_get_right_analog_inputs(uint8_t* rdram, recomp_context* ctx) {
    float* x_out = _arg<0, float*>(rdram, ctx);
    float* y_out = _arg<1, float*>(rdram, ctx);

    // Don't return right analog inputs while game input is disabled.
    if (recompinput::game_input_disabled()) {
        *x_out = 0.0f;
        *y_out = 0.0f;
        return;
    }

    // TODO: Use controller number.
    recompinput::get_right_analog(0, x_out, y_out);
}

extern "C" void recomp_set_right_analog_suppressed(uint8_t* rdram, recomp_context* ctx) {
    s32 suppressed = _arg<0, s32>(rdram, ctx);

    recompinput::set_right_analog_suppressed(suppressed);
}

constexpr uint32_t k1_to_phys(uint32_t addr) {
    return addr & 0x1FFFFFFF;
}

extern "C" void osPiReadIo_recomp(RDRAM_ARG recomp_context * ctx) {
    uint32_t devAddr = recomp::rom_base | ctx->r4;
    gpr dramAddr = ctx->r5;
    uint32_t physical_addr = k1_to_phys(devAddr);

    if (physical_addr > recomp::rom_base) {
        // cart rom
        recomp::do_rom_pio(PASS_RDRAM dramAddr, physical_addr);
    } else {
        // sram
        assert(false && "SRAM ReadIo unimplemented");
    }

    ctx->r2 = 0;
}

// u32 rom_addr, void *ram_addr, u32 size
extern "C" void recomp_load_overlays_by_rom(uint8_t* rdram, recomp_context* ctx) {
    u32 rom_addr = _arg<0, u32>(rdram, ctx);
    PTR(void) ram_addr = _arg<1, PTR(void)>(rdram, ctx);
    u32 size = _arg<2, u32>(rdram, ctx);

    load_overlays(rom_addr, ram_addr, size);
}

extern "C" void recomp_abort(uint8_t* rdram, recomp_context* ctx) {
    std::string msg = _arg_string<0>(rdram, ctx);
    recompui::message_box(msg.c_str());
    assert(false);
    ultramodern::error_handling::quick_exit(__FILE__, __LINE__, __FUNCTION__);
}

extern "C" void recomp_xxh3(uint8_t* rdram, recomp_context* ctx) {
    PTR(void) data = _arg<0, PTR(void)>(rdram, ctx);
    u32 size = _arg<1, u32>(rdram, ctx);
    XXH3_state_t xxh3;
    XXH3_64bits_reset(&xxh3);

    // Hash 1 byte at a time to account for byteswapping.
    for (size_t i = 0; i < size; i++) {
        XXH3_64bits_update(&xxh3, TO_PTR(u8, data + i), 1);
    }

    uint64_t ret = XXH3_64bits_digest(&xxh3);
    
    ctx->r2 = (int32_t)(ret >> 32);
    ctx->r3 = (int32_t)(ret >> 0);
}
