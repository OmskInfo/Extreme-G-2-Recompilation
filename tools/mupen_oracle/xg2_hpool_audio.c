// xg2_hpool_audio.c
// Custom mupen64plus audio plugin that dumps XG2's handle pool + physics overlay
// state every 120 frames for 1:1 diffing against the recomp's XG2_HPOOL_DUMP
// output (app/main.cpp xg2_dbg_b1558).
//
// Build:
//   g++ -shared -O2 -static-libgcc -static-libstdc++ \
//       -I/c/Users/pi/mupen64plus/mupen64plus-core/src \
//       -DM64P_PLUGIN_PROTOTYPES -DM64P_COMMON_PROTOTYPES \
//       -o mupen64plus-audio-hpooldump.dll xg2_hpool_audio.c
//
// Install:
//   cp mupen64plus-audio-hpooldump.dll /c/Users/pi/game/tools/Release/
//
// Run:
//   cd /c/Users/pi/game/tools/Release
//   ./mupen64plus-ui-console.exe --audio mupen64plus-audio-hpooldump.dll \
//       --video mupen64plus-video-rice --rsp mupen64plus-rsp-hle \
//       --input mupen64plus-input-sdl /c/Users/pi/game/xg2.z64
//
// Output: hpool_mupen.log in the cwd (same dir as mupen64plus-ui-console.exe)
//
// 1:1 field map vs the recomp's xg2_dbg_b1558 dump (see app/main.cpp):
//   POOL_HEAD/SZ/FREE_HDL/HANDLE_TBL: 0x801823DC/0x801823E0/0x801823D4/0x801823D0
//   Physics overlay floats (func_800F0600 reads): 0x800E6F98..0x800E714C
//   stream-asset dest: 0x800EC400
//   bike+0x298 (surface), bike+0x3B0 (coll state), curTri int16 at lower 16 bits

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <windows.h>

#include "api/m64p_types.h"
#include "api/m64p_plugin.h"
#include "api/m64p_common.h"
#include "api/m64p_frontend.h"

// ---- Globals ----
static unsigned char  *g_rdram         = NULL;   // RDRAM pointer (set in InitiateAudio)
static ptr_CoreDoCommand g_CoreDoCommand = NULL; // Resolved at PluginStartup
static FILE          *g_log           = NULL;   // hpool_mupen.log

// Capture rates:
//   COMPACT_DUMP_EVERY_N: dump 1-line summary every N frames (1 = per-VI, 60 Hz).
//   FULL_DUMP_EVERY_N:    dump full xg2_dbg_b1558 mirror every N frames (30 = 2 Hz at 60fps).
// Dense compact capture lets us pinpoint the exact VI where state diverges from the
// recomp log; the throttled full dump keeps full per-field visibility without
// blowing up the log.
static const int      COMPACT_DUMP_EVERY_N = 1;
static const int      FULL_DUMP_EVERY_N    = 30;
static int            g_compact_n          = 0;
static int            g_full_n             = 0;
static unsigned int   g_first_dump_frame   = 0xFFFFFFFFu;

// ---- Big-endian N64 read helpers ----
// mupen64plus stores RDRAM in N64 byte order (MSB at low address).
// To get a host-order uint32 / float, byte-swap the 4 bytes.
static uint32_t rd32(uint32_t addr) {
    if (!g_rdram) return 0;
    uint32_t v;
    memcpy(&v, g_rdram + (addr & 0x1FFFFFFF), 4);
    return _byteswap_ulong(v);
}
static float rd_f32(uint32_t addr) {
    if (!g_rdram) return 0.0f;
    uint32_t w = rd32(addr);
    float f;
    memcpy(&f, &w, 4);
    return f;
}

// ---- Compact per-VI dump (1 line: gate/rc/pool/curTri/surfY) ----
// Used at 60 Hz to find the exact VI where state diverges from the recomp.
// Fields: D_80091E74 (gate countdown 0..419), D_80173C28 (racer count),
// POOL_HEAD, curTri int16, bike+0x29C (surface Y, the 0/-0.7 indicator).
static void compact_dump_now(unsigned int frame) {
    if (!g_log || !g_rdram) return;
    uint32_t gate = rd32(0x80091E74);
    uint32_t rc   = rd32(0x80173C28);
    uint32_t pool = rd32(0x801823DC);
    uint32_t cs   = rd32(0x80170880u + 0x3B0);
    int16_t curTri = (int16_t)(cs & 0xFFFF);
    float surfY = rd_f32(0x80170880u + 0x29C);
    fprintf(g_log, "[hc] VI=%u gate=%u rc=%u pool=%08X curTri=%d surfY=%g\n",
            frame, gate, rc, pool, (int)curTri, (double)surfY);
}

// ---- The full dump (mirrors XG2_HPOOL_DUMP in app/main.cpp) ----
static void dump_now(unsigned int frame) {
    if (!g_log || !g_rdram) return;

    uint32_t pool  = rd32(0x801823DC);
    uint32_t sz    = rd32(0x801823E0);
    uint32_t freeH = rd32(0x801823D4);
    uint32_t tbl   = rd32(0x801823D0);
    fprintf(g_log, "[hpool-dump] POOL_HEAD=0x%08X size=0x%X freeH=0x%08X tbl=0x%08X\n",
            pool, sz, freeH, tbl);

    if (pool >= 0x80000000u && pool < 0x80800000u) {
        fprintf(g_log, "  pool[0..3]=%08X %08X %08X %08X\n",
                rd32(pool), rd32(pool+4), rd32(pool+8), rd32(pool+12));
    }

    static const uint32_t OVF[] = {
        0x800E6F98, 0x800E6F9C, 0x800E6FA0,
        0x800E6F8C, 0x800E6F90, 0x800E6F94,
        0x800E7134, 0x800E7138, 0x800E713C, 0x800E7140, 0x800E7144, 0x800E7148, 0x800E714C
    };
    fprintf(g_log, "  -- physics overlay floats (rodata) --\n");
    for (size_t i = 0; i < sizeof(OVF)/sizeof(OVF[0]); i++) {
        uint32_t a = OVF[i];
        fprintf(g_log, "    0x%08X = 0x%08X (f=%g)\n", a, rd32(a), (double)rd_f32(a));
    }

    fprintf(g_log, "  -- stream-asset @0x800EC400: [0]=0x%08X [4]=0x%08X --\n",
            rd32(0x800EC400), rd32(0x800EC404));

    uint32_t bike = 0x80170880u;
    fprintf(g_log, "  -- bike+0x298 (SURFACE) = (f=%g, f=%g, f=%g) --\n",
            (double)rd_f32(bike+0x298),
            (double)rd_f32(bike+0x29C),
            (double)rd_f32(bike+0x2A0));

    uint32_t cs = rd32(bike+0x3B0);
    int16_t curTri = (int16_t)(cs & 0xFFFF);
    fprintf(g_log, "  -- bike+0x3B0..+0x3B7 = %08X %08X (curTri int16 = %d) --\n",
            cs, rd32(bike+0x3B4), (int)curTri);

    fflush(g_log);
}

// ---- Frame callback (registered via M64CMD_SET_FRAME_CALLBACK) ----
static void CALL FrameCallback(unsigned int frame) {
    if (g_first_dump_frame == 0xFFFFFFFFu) g_first_dump_frame = frame;
    if ((g_compact_n++ % COMPACT_DUMP_EVERY_N) == 0) {
        compact_dump_now(frame);
    }
    if ((g_full_n++ % FULL_DUMP_EVERY_N) == 0) {
        dump_now(frame);
    }
}

// ---- mupen64plus plugin exports ----

EXPORT m64p_error CALL PluginGetVersion(m64p_plugin_type *PluginType, int *PluginVersion,
                                        int *APIVersion, const char **PluginNamePtr, int *Capabilities) {
    if (PluginType)    *PluginType    = M64PLUGIN_AUDIO;
    if (PluginVersion) *PluginVersion = 0x00010000;
    if (APIVersion)    *APIVersion    = 0x020000;
    if (PluginNamePtr) *PluginNamePtr = "XG2-HPOOL-DUMPER";
    if (Capabilities)  *Capabilities  = 0;
    return M64ERR_SUCCESS;
}

EXPORT m64p_error CALL PluginStartup(m64p_dynlib_handle CoreLibHandle, void *Context,
                                     void (*DebugCallback)(void *, int, const char *)) {
    (void)Context; (void)DebugCallback;
    if (!g_log) g_log = fopen("hpool_mupen.log", "w");
    if (g_log) {
        fprintf(g_log, "[hpool-dump] === PluginStartup: XG2-HPOOL-DUMPER loaded ===\n");
        fflush(g_log);
    }
    g_CoreDoCommand = (ptr_CoreDoCommand)GetProcAddress((HMODULE)CoreLibHandle, "CoreDoCommand");
    if (g_CoreDoCommand) {
        m64p_frame_callback cb = FrameCallback;
        g_CoreDoCommand(M64CMD_SET_FRAME_CALLBACK, 0, (void *)cb);
        if (g_log) fprintf(g_log, "[hpool-dump] frame callback registered\n");
    } else if (g_log) {
        fprintf(g_log, "[hpool-dump] WARN: CoreDoCommand not found in core - falling back to ProcessAList polls\n");
    }
    return M64ERR_SUCCESS;
}

EXPORT m64p_error CALL PluginShutdown(void) {
    if (g_CoreDoCommand) g_CoreDoCommand(M64CMD_SET_FRAME_CALLBACK, 0, NULL);
    if (g_log) { fflush(g_log); fclose(g_log); g_log = NULL; }
    g_CoreDoCommand = NULL;
    return M64ERR_SUCCESS;
}

EXPORT int CALL InitiateAudio(AUDIO_INFO Audio_Info) {
    g_rdram = Audio_Info.RDRAM;
    g_compact_n = 0;
    g_full_n = 0;
    g_first_dump_frame = 0xFFFFFFFFu;
    if (g_log) {
        fprintf(g_log, "[hpool-dump] InitiateAudio: RDRAM=%p (size %u MB)\n",
                (void *)g_rdram, 8);
        fflush(g_log);
    }
    return 1;
}

// ---- Audio plugin stubs (we're a "silent" plugin; the real audio still works via the sdl plugin if loaded) ----
EXPORT void CALL AiDacrateChanged(int SystemType) { (void)SystemType; }
EXPORT void CALL AiLenChanged(void) {}
EXPORT int  CALL RomOpen(void) { return 1; }
EXPORT void CALL RomClosed(void) { g_rdram = NULL; }
EXPORT void CALL ProcessAList(void) {
    // Fallback if CoreDoCommand unavailable - poll once per audio list
    static int fallback_n = 0;
    if (g_CoreDoCommand == NULL && g_rdram && (fallback_n++ % 32) == 0) {
        compact_dump_now(0);
    }
}
EXPORT void CALL SetSpeedFactor(int percent) { (void)percent; }
EXPORT void CALL VolumeUp(void) {}
EXPORT void CALL VolumeDown(void) {}
EXPORT int  CALL VolumeGetLevel(void) { return 0; }
EXPORT void CALL VolumeSetLevel(int level) { (void)level; }
EXPORT void CALL VolumeMute(void) {}
EXPORT const char * CALL VolumeGetString(void) { return "Muted"; }

// DLL entry point
BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved) {
    (void)hinstDLL; (void)fdwReason; (void)lpvReserved;
    return TRUE;
}
