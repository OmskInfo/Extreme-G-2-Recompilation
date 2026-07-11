// xg2_trackdump_audio.c
// Custom mupen64plus audio plugin: dump the ENTIRE 8MB RDRAM (word-normalized) once the
// attract/demo race is running, for a byte-level 1:1 diff of loaded TRACK DATA (collision mesh,
// route/rail records) against our recomp port's XG2_RDRAMDUMP output. Tests the theory that the
// port doesn't read the map/route data 100% correctly.
//
// Dump rule (must MATCH the port's xg2_rdram_dump in app/main.cpp):
//   racerCount(0x80173C28) >= 1 && racePhase(0x80181E48) == 0, stable for 240 frame-callbacks
//   (~4s at 60 VI/s; the port uses 120 game frames at 30fps = same wall time), then dump ONCE.
//
// Output (in the cwd, i.e. tools/mupen_oracle/Release):
//   xg2_rdram_mupen.bin   8MB, logical words written host-LE (matches the recomp's in-memory layout)
//   xg2_rdram_mupen.txt   manifest: frame + key global pointers for the diff tool
//
// Build:
//   g++ -shared -O2 -static-libgcc \
//       -I tools/mupen_oracle/mupen64_src/mupen64plus-bundle-src-2.6.0/source/mupen64plus-core/src \
//       -DM64P_PLUGIN_PROTOTYPES \
//       -o tools/mupen_oracle/Release/mupen64plus-audio-trackdump.dll \
//       tools/mupen_oracle/xg2_trackdump_audio.c
//
// Run (from tools/mupen_oracle/Release):
//   ./mupen64plus-ui-console.exe --audio mupen64plus-audio-trackdump.dll \
//       --video mupen64plus-video-rice --rsp mupen64plus-rsp-hle \
//       --input mupen64plus-input-sdl ../../../xg2.z64
//   (no input needed: the game's own attract mode reaches a demo race hands-free)

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <windows.h>

#include "api/m64p_types.h"
#include "api/m64p_plugin.h"
#include "api/m64p_common.h"
#include "api/m64p_frontend.h"

static unsigned char     *g_rdram = NULL;
static ptr_CoreDoCommand  g_CoreDoCommand = NULL;
static FILE              *g_log = NULL;
static int                g_stable = 0;
static int                g_dumped = 0;

// This mupen64plus build stores RDRAM words in HOST order (verified empirically 2026-07-09:
// raw reads of D_8017CCB8 match the recomp's value exactly, byteswapped reads do not — the
// old hpool plugin's "N64 byte order" comment is wrong for this core build). No swap needed.
static uint32_t rd32(uint32_t addr) {
    if (!g_rdram) return 0;
    uint32_t v;
    memcpy(&v, g_rdram + (addr & 0x1FFFFFFF), 4);
    return v;
}

static void dump_all(unsigned int frame) {
    FILE *f = fopen("xg2_rdram_mupen.bin", "wb");
    if (!f) { if (g_log) fprintf(g_log, "[trackdump] FAILED to open bin\n"); return; }
    // RDRAM words are already host-order (same layout as the recomp's rdram buffer) — raw dump
    fwrite(g_rdram, 1, 0x800000, f);
    fclose(f);

    FILE *m = fopen("xg2_rdram_mupen.txt", "w");
    if (m) {
        uint32_t cb  = rd32(0x8017CCB8);
        uint32_t c8  = (cb  >= 0x80000000u && cb  < 0x80800000u) ? rd32(cb + 8)    : 0;
        uint32_t msh = (c8  >= 0x80000000u && c8  < 0x80800000u) ? rd32(c8 + 0x38) : 0;
        uint32_t trk = rd32(0x80174BF8);
        uint32_t col = (trk >= 0x80000000u && trk < 0x80800000u) ? rd32(trk + 0x84) : 0;
        fprintf(m, "frame=%u\n", frame);
        fprintf(m, "rcnt=%u phase=%u\n", rd32(0x80173C28), rd32(0x80181E48));
        fprintf(m, "D_8017CCB8=%08X\n", cb);
        fprintf(m, "level(c8)=%08X\n", c8);
        fprintf(m, "mesh(c8+0x38)=%08X\n", msh);
        fprintf(m, "D_80174BF8=%08X\n", trk);
        fprintf(m, "coll(trk+0x84)=%08X\n", col);
        fprintf(m, "bikePos=%08X %08X %08X\n",
                rd32(0x80170880 + 0x1C), rd32(0x80170880 + 0x20), rd32(0x80170880 + 0x24));
        fclose(m);
    }
    if (g_log) { fprintf(g_log, "[trackdump] DUMPED 8MB at frame %u\n", frame); fflush(g_log); }
}

static void CALL FrameCallback(unsigned int frame) {
    if (!g_rdram) return;
    // [mode-watch] HUD investigation: log every transition of the game mode, the HUD object-table
    // pointer, and the HUD layout-list pointer, to see how the REAL mode-6 contest race gets its HUD.
    {
        static uint32_t lastMode = 0xFFFFFFFF, lastTbl = 0xFFFFFFFF, lastLay = 0xFFFFFFFF;
        uint32_t md  = rd32(0x80184580);
        uint32_t tbl = rd32(0x80168FAC);
        uint32_t lay = rd32(0x80181EF8);
        if ((md != lastMode || tbl != lastTbl || lay != lastLay) && g_log) {
            fprintf(g_log, "[mode] frame=%u mode=%08X objTbl=%08X layout=%08X rcnt=%u\n",
                    frame, md, tbl, lay, rd32(0x80173C28));
            fflush(g_log);
            lastMode = md; lastTbl = tbl; lastLay = lay;
        }
    }
    if (g_dumped) return;
    uint32_t rcnt  = rd32(0x80173C28);
    uint32_t phase = rd32(0x80181E48);
    // MANUAL race detector: contest races also run rcnt==1 (AI are not "racers"), so distinguish
    // from the attract demo via the attract flags D_80092B88 & 0x5000 -- the same bits that gate
    // the HUD draw in func_8006D1EC. Clear = a real player race with a visible HUD.
    uint32_t attract = rd32(0x80092B88) & 0x5000;
    if (rcnt >= 1 && phase == 0 && attract == 0) {
        if (++g_stable == 240) { g_dumped = 1; dump_all(frame); }
    } else {
        g_stable = 0;
    }
    if (g_log && (frame % 600) == 0) {
        fprintf(g_log, "[trackdump] frame=%u rcnt=%u phase=%u stable=%d\n", frame, rcnt, phase, g_stable);
        fflush(g_log);
    }
}

EXPORT m64p_error CALL PluginGetVersion(m64p_plugin_type *PluginType, int *PluginVersion,
                                        int *APIVersion, const char **PluginNamePtr, int *Capabilities) {
    if (PluginType)    *PluginType    = M64PLUGIN_AUDIO;
    if (PluginVersion) *PluginVersion = 0x00010000;
    if (APIVersion)    *APIVersion    = 0x020000;
    if (PluginNamePtr) *PluginNamePtr = "XG2-TRACKDUMP";
    if (Capabilities)  *Capabilities  = 0;
    return M64ERR_SUCCESS;
}

EXPORT m64p_error CALL PluginStartup(m64p_dynlib_handle CoreLibHandle, void *Context,
                                     void (*DebugCallback)(void *, int, const char *)) {
    (void)Context; (void)DebugCallback;
    if (!g_log) g_log = fopen("trackdump_mupen.log", "w");
    if (g_log) { fprintf(g_log, "[trackdump] PluginStartup\n"); fflush(g_log); }
    g_CoreDoCommand = (ptr_CoreDoCommand)GetProcAddress((HMODULE)CoreLibHandle, "CoreDoCommand");
    if (g_CoreDoCommand) {
        m64p_frame_callback cb = FrameCallback;
        g_CoreDoCommand(M64CMD_SET_FRAME_CALLBACK, 0, (void *)cb);
        if (g_log) { fprintf(g_log, "[trackdump] frame callback registered\n"); fflush(g_log); }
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
    g_stable = 0;
    g_dumped = 0;
    if (g_log) { fprintf(g_log, "[trackdump] InitiateAudio RDRAM=%p\n", (void *)g_rdram); fflush(g_log); }
    return 1;
}

EXPORT void CALL AiDacrateChanged(int SystemType) { (void)SystemType; }
EXPORT void CALL AiLenChanged(void) {}
EXPORT int  CALL RomOpen(void) { return 1; }
EXPORT void CALL RomClosed(void) { g_rdram = NULL; }
EXPORT void CALL ProcessAList(void) {}
EXPORT void CALL SetSpeedFactor(int percent) { (void)percent; }
EXPORT void CALL VolumeUp(void) {}
EXPORT void CALL VolumeDown(void) {}
EXPORT int  CALL VolumeGetLevel(void) { return 0; }
EXPORT void CALL VolumeSetLevel(int level) { (void)level; }
EXPORT void CALL VolumeMute(void) {}
EXPORT const char * CALL VolumeGetString(void) { return "Muted"; }

BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved) {
    (void)hinstDLL; (void)fdwReason; (void)lpvReserved;
    return TRUE;
}
