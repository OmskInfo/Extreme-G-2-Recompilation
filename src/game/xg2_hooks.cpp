// Host-side hooks called from the fork's patched recompiled code (RecompOutput/boot_code.c).
// Ported from the Windows-only app/main.cpp: Win32 calls are replaced by the portable shims below.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <fstream>
#include <vector>
#include <memory>
#include <filesystem>
#include <thread>
#include <chrono>
#include <atomic>
#include <exception>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <Windows.h>
#else
#include <sys/mman.h>
#endif

#ifdef _WIN32
#include "SDL.h"
#else
#include "SDL2/SDL.h"
#endif

#include "recomp.h"
#include "funcs.h"
#include "librecomp/game.hpp"
#include "librecomp/addresses.hpp"
#include "ultramodern/ultramodern.hpp"
#include "librecomp/overlays.hpp"
#include "librecomp/rsp.hpp"
#include <ultramodern/ultramodern.hpp>
#include <ultramodern/input.hpp>
#include <ultramodern/save.hpp>

extern "C" void osContInit_recomp(uint8_t* rdram, recomp_context* ctx);


// Keyboard and mouse state for the XG2_FLYCAM debug camera, read through SDL on every platform.
namespace {
    struct XG2Point { int x = 0; int y = 0; };
    enum : int { XG2_VK_RBUTTON = 0x02, XG2_VK_SHIFT = 0x10 };

    short xg2_key_state(int vk) {
        if (vk == XG2_VK_RBUTTON) {
            return (SDL_GetGlobalMouseState(nullptr, nullptr) & SDL_BUTTON(SDL_BUTTON_RIGHT)) ? (short)0x8000 : 0;
        }
        const Uint8* keys = SDL_GetKeyboardState(nullptr);
        if (keys == nullptr) {
            return 0;
        }
        if (vk == XG2_VK_SHIFT) {
            return (keys[SDL_SCANCODE_LSHIFT] || keys[SDL_SCANCODE_RSHIFT]) ? (short)0x8000 : 0;
        }
        if (vk >= 'A' && vk <= 'Z') {
            return keys[SDL_SCANCODE_A + (vk - 'A')] ? (short)0x8000 : 0;
        }
        return 0;
    }

    void xg2_cursor_pos(XG2Point* p) {
        SDL_GetGlobalMouseState(&p->x, &p->y);
    }
}

extern "C" void func_8004E094(uint8_t* rdram, recomp_context* ctx);

static std::atomic<float> g_xg2_cam_floor{110.0f};
static std::atomic<float> g_xg2_cam_steep_threshold{0.75f};
static std::atomic<int> g_xg2_cam_enabled{1};
static std::atomic<float> g_xg2_cam_eye[3]{{0.0f}, {0.0f}, {0.0f}};
static std::atomic<float> g_xg2_cam_bike[3]{{0.0f}, {0.0f}, {0.0f}};
static std::atomic<float> g_xg2_cam_up[3]{{0.0f}, {1.0f}, {0.0f}};
static std::atomic<float> g_xg2_cam_local_height{0.0f};
static std::atomic<float> g_xg2_cam_world_height{0.0f};
static std::atomic<int> g_xg2_spectator_active{0};

extern "C" void xg2_spectator_set_active(int active) {
    g_xg2_spectator_active.store(active ? 1 : 0, std::memory_order_relaxed);
}

extern "C" int xg2_spectator_is_active() {
    return g_xg2_spectator_active.load(std::memory_order_relaxed);
}

// The original renderer drops an object when its distance exceeds the current
// chase-camera range. The spectator needs the same submitted scene from a
// different position, so its mode temporarily disables that one submission
// gate. This does not change the main camera matrix or camera collision.
extern "C" int xg2_spectator_wide_cull() {
    return xg2_spectator_is_active();
}

extern "C" void xg2_camera_tuning_get(float* floor, float* steep, int* enabled,
                                        float* eye, float* bike, float* up,
                                        float* local_height, float* world_height) {
    *floor = g_xg2_cam_floor.load();
    *steep = g_xg2_cam_steep_threshold.load();
    *enabled = g_xg2_cam_enabled.load();
    for (int i = 0; i < 3; i++) {
        eye[i] = g_xg2_cam_eye[i].load();
        bike[i] = g_xg2_cam_bike[i].load();
        up[i] = g_xg2_cam_up[i].load();
    }
    *local_height = g_xg2_cam_local_height.load();
    *world_height = g_xg2_cam_world_height.load();
}

extern "C" void xg2_camera_tuning_set(float floor, float steep, int enabled) {
    g_xg2_cam_floor.store(floor);
    g_xg2_cam_steep_threshold.store(steep);
    g_xg2_cam_enabled.store(enabled ? 1 : 0);
}

// dynamic trace hook for identifying libultra functions: logs the call + its MIPS args
// (a0..a3 = r4..r7). Injected at the top of chosen functions by tools/patch_libultra.py.
#include <map>
#include <string>
static std::map<std::string,long> g_trace_n;
extern "C" void xg2_trace(const char* lbl, uint8_t* rdram, recomp_context* ctx) {
    long n = ++g_trace_n[lbl];
    if (n <= 8) {
        printf("[trace] %-16s a0=0x%08X a1=0x%08X a2=0x%08X a3=0x%08X", lbl,
               (uint32_t)ctx->r4, (uint32_t)ctx->r5, (uint32_t)ctx->r6, (uint32_t)ctx->r7);
        uint32_t a0 = (uint32_t)ctx->r4;
        if (a0 >= 0x80000000u && a0 < 0x80800000u)  // dump first words at a0 (e.g. B1 file header)
            printf(" | [a0]: %08X %08X %08X %08X", (uint32_t)MEM_W(0,ctx->r4), (uint32_t)MEM_W(4,ctx->r4),
                   (uint32_t)MEM_W(8,ctx->r4), (uint32_t)MEM_W(0xC,ctx->r4));
        printf("\n"); fflush(stdout);
    } else if ((n % 60) == 0) {
        // periodic: is the per-frame loop actually advancing?
        printf("[trace] %-16s iter=%ld\n", lbl, n);
        fflush(stdout);
    }
}

// XG2 PI/asset-DMA bridge. Replaces func_8008E518 (the game's osEPiStartDma-equivalent: it builds
// an OSIoMesg and sends it to the custom PI manager, then the caller blocks on the retQueue waiting
// for completion). The recompiled PI path pokes dead PI hardware, so the DMA never completes and the
// game deadlocks. We do the transfer synchronously straight out of the loaded ROM image and post the
// completion to the retQueue, bypassing the manager entirely (it just idles on its cmd queue).
// ABI (decoded from func_8008E518): a2=dir(0=read), a3=devAddr, sp+0x10=dramAddr, sp+0x14=size,
// sp+0x18=retQueue. OSIoMesg it builds: type@0, pri@2, retQueue@4, dramAddr@8, devAddr@0xC, size@0x10.
extern "C" void xg2_epi_dma(uint8_t* rdram, recomp_context* ctx) {
    uint32_t dir      = (uint32_t)ctx->r6;
    uint32_t devAddr  = (uint32_t)ctx->r7;
    uint32_t dramAddr = (uint32_t)MEM_W(0x10, ctx->r29);
    uint32_t size     = (uint32_t)MEM_W(0x14, ctx->r29);
    uint32_t retQ     = (uint32_t)MEM_W(0x18, ctx->r29);
    uint32_t phys = (devAddr | recomp::rom_base) & 0x1FFFFFFF;   // mirror librecomp osPiStartDma
    uint32_t off  = phys - recomp::rom_base;
    auto romspan = recomp::get_rom();
    static int warn = 0;
    static int logn = 0;
    if (++logn <= 20) {
        printf("[xg2dma] #%d ra=0x%08X r4=0x%08X r5=0x%08X r6=0x%08X r7=0x%08X | sp=0x%08X +10=0x%08X +14=0x%08X +18=0x%08X +1c=0x%08X\n",
               logn, (uint32_t)ctx->r31, (uint32_t)ctx->r4, (uint32_t)ctx->r5, (uint32_t)ctx->r6, (uint32_t)ctx->r7,
               (uint32_t)ctx->r29, (uint32_t)MEM_W(0x10, ctx->r29), (uint32_t)MEM_W(0x14, ctx->r29),
               (uint32_t)MEM_W(0x18, ctx->r29), (uint32_t)MEM_W(0x1c, ctx->r29));
        printf("[xg2dma] #%d dir=%u dev=0x%08X phys=0x%08X off=0x%X dram=0x%08X size=0x%X retQ=0x%08X first=",
               logn, dir, devAddr, phys, off, dramAddr, size, retQ);
        if (dir == 0 && (uint64_t)off + 8 <= romspan.size())
            printf("%02X%02X%02X%02X %02X%02X%02X%02X", romspan[off],romspan[off+1],romspan[off+2],romspan[off+3],
                   romspan[off+4],romspan[off+5],romspan[off+6],romspan[off+7]);
        printf("\n"); fflush(stdout);
    }
    if (dir == 0) {                                              // DMA read: ROM -> RDRAM
        if ((uint64_t)off + size <= romspan.size()) {
            for (uint32_t i = 0; i < size; i++) MEM_B(i, dramAddr) = romspan[off + i];
        } else if (++warn <= 12) {
            printf("[xg2dma] OOB read dev=0x%08X off=0x%X size=0x%X romsz=0x%zX\n",
                   devAddr, off, size, romspan.size()); fflush(stdout);
        }
    } else if (++warn <= 12) {
        printf("[xg2dma] write dir=%u dev=0x%08X size=0x%X (ignored)\n", dir, devAddr, size); fflush(stdout);
    }
    if (retQ) ultramodern::enqueue_external_message_src(retQ, (OSMesg)0, false,
                                                        ultramodern::EventMessageSource::Pi);
    ctx->r2 = 0;
}

// The audio frame (func_8005C538) reads AI_LEN through KSEG1 rather than calling osAiGetLength. KSEG1 is
// plain memory here, so store the runtime's queued byte count where that read lands.
extern "C" void xg2_ai_len_mirror(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    *reinterpret_cast<uint32_t*>(rdram + 0x24500004u) = ultramodern::get_remaining_audio_bytes();
}

// XG2 PI raw-DMA bridge (option C). Replaces func_8008D0A8 = __osEPiRawStartDma, the SINGLE
// hardware choke point the PI manager thread (func_8008DE28) calls for every DMA. The recompiled
// body pokes dead PI regs (PI_DRAM/CART_ADDR 0xA46000xx, PI_WR/RD_LEN) and then the manager blocks
// forever on the PI-done event (queue 0x8018C1E8) that never fires. We do the transfer out of the
// ROM image synchronously and post the PI completion event, so the manager's normal flow
// (osRecvMesg PI-done -> osSendMesg retQueue) completes for ALL DMAs. Every other piece of the
// game's DMA machinery (func_8008E518=osEPiStartDma, the OSIoMesg, the manager loop) runs unchanged.
// ABI (decoded): a0=direction(0=read cart->RDRAM,1=write), a1=devAddr, a2=dramAddr, a3=size.
extern "C" void xg2_pi_rawdma(uint8_t* rdram, recomp_context* ctx) {
    uint32_t dir      = (uint32_t)ctx->r4;
    uint32_t devAddr  = (uint32_t)ctx->r5;
    gpr      dramAddr = (gpr)(int32_t)ctx->r6;  // SIGN-EXTEND: the MEM_* macros need the gpr form
    uint32_t size     = (uint32_t)ctx->r7;
    uint32_t phys = (devAddr | recomp::rom_base) & 0x1FFFFFFF;   // mirror the game's (devAddr|romBase)&0x1FFFFFFF
    uint32_t off  = phys - recomp::rom_base;
    auto romspan = recomp::get_rom();
    static int logn = 0, warn = 0;
    if (++logn <= 24) {
        printf("[xg2pi] #%d dir=%u dev=0x%08X off=0x%X dram=0x%08X size=0x%X first=", logn, dir, devAddr, off, (uint32_t)ctx->r6, size);
        if (dir == 0 && size && (uint64_t)off + 4 <= romspan.size())
            printf("%02X%02X%02X%02X", romspan[off],romspan[off+1],romspan[off+2],romspan[off+3]);
        printf("\n"); fflush(stdout);
    }
    // WRITER-WATCH: catch any DMA covering the corrupt physics-constant region (black-race root cause)
    { uint32_t d = (uint32_t)ctx->r6;
      if (dir == 0 && d <= 0x800E6F98u && 0x800E6F98u < d + size) {
          printf("[WRITER-6F98] PI DMA romoff=0x%X -> dram=0x%08X size=0x%X (covers 0x800E6F98 at +0x%X)\n",
                 off, d, size, 0x800E6F98u - d); fflush(stdout); } }
    if (dir == 0 && size) {                                      // DMA read: cart ROM -> RDRAM
        if ((uint64_t)off + size <= romspan.size()) {
            for (uint32_t i = 0; i < size; i++) MEM_B(i, dramAddr) = romspan[off + i];
            if (logn <= 24) { printf("[xg2pi]    readback [dram]=%08X %08X\n",
                (uint32_t)MEM_W(0, dramAddr), (uint32_t)MEM_W(4, dramAddr)); fflush(stdout); }
        }
        else if (++warn <= 12) {
            printf("[xg2pi] OOB dev=0x%08X off=0x%X size=0x%X romsz=0x%zX\n", devAddr, off, size, romspan.size()); fflush(stdout);
        }
    } else if (dir != 0 && ++warn <= 12) {
        printf("[xg2pi] write dir=%u dev=0x%08X size=0x%X (ignored)\n", dir, devAddr, size); fflush(stdout);
    }
    // Post PI-done to the manager's PI event queue (created in func_8008CF18: osCreateMesgQueue
    // 0x8018C1E8 + osSetEventMesg OS_EVENT_PI msg 0x22222222) so the manager's osRecvMesg unblocks.
    ultramodern::enqueue_external_message_src((PTR(OSMesgQueue))0x8018C1E8, (OSMesg)0x22222222, false,
                                              ultramodern::EventMessageSource::Pi);
    ctx->r2 = 0;
}

// ===== WALL #3 p6 FIX: replace the broken recompiled LHUF decoder (func_8005B224) with a faithful
// C port of tools/lhuf.py (LZHUF = Okumura adaptive-Huffman + LZSS). The recompiled decoder produces
// garbage (verified: identical staged input, but output at 0x800E6E40 = 54DB0000 00... instead of the
// correct string-table offsets 000004fc 0000050a...). The game uses fill=0x00. Output bytes are
// written via MEM_B (^3 swap) so the game's word reads (MEM_W, native) see correct big-endian values.
#define LH_N 4096
#define LH_F 60
#define LH_THRESHOLD 2
#define LH_N_CHAR (256 - LH_THRESHOLD + LH_F)   /* 314 */
#define LH_T (LH_N_CHAR*2 - 1)                   /* 627 */
#define LH_R (LH_T - 1)                          /* 626 */
#define LH_MAX_FREQ 0x8000
static const uint8_t lhuf_d_code[256] = {
0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,2,
3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,4,4,4,4,4,4,4,4,5,5,5,5,5,5,5,5,
6,6,6,6,6,6,6,6,7,7,7,7,7,7,7,7,8,8,8,8,8,8,8,8,9,9,9,9,9,9,9,9,
10,10,10,10,10,10,10,10,11,11,11,11,11,11,11,11,12,12,12,12,13,13,13,13,
14,14,14,14,15,15,15,15,16,16,16,16,17,17,17,17,18,18,18,18,19,19,19,19,
20,20,20,20,21,21,21,21,22,22,22,22,23,23,23,23,24,24,25,25,26,26,27,27,
28,28,29,29,30,30,31,31,32,32,33,33,34,34,35,35,36,36,37,37,38,38,39,39,
40,40,41,41,42,42,43,43,44,44,45,45,46,46,47,47,48,49,50,51,52,53,54,55,
56,57,58,59,60,61,62,63 };
static const uint8_t lhuf_d_len[256] = {
3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,
3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,3,
4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,
4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,
4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,4,
5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,
5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,
5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,
5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,5,
6,6,6,6,6,6,6,6,6,6,6,6,6,6,6,6,
6,6,6,6,6,6,6,6,6,6,6,6,6,6,6,6,
6,6,6,6,6,6,6,6,6,6,6,6,6,6,6,6,
7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,
7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,
7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,7,
8,8,8,8,8,8,8,8,8,8,8,8,8,8,8,8 };
namespace {
struct LHuf {
    const uint8_t* rom; uint8_t* rd; uint32_t rdoff; int use_rom;
    uint32_t pos, comp_len; int buf, nbits;
    int freq[LH_T+1]; int son[LH_T]; int prnt[LH_T + LH_N_CHAR]; uint8_t text[LH_N];
    int rbyte(uint32_t i){ if(i>=comp_len) return 0; return use_rom ? rom[i] : rd[(rdoff+i)^3]; }
    int get_bit(){ if(nbits==0){ buf=rbyte(pos); pos++; nbits=8; } nbits--; return (buf>>nbits)&1; }
    int get_byte(){ int v=0; for(int i=0;i<8;i++) v=(v<<1)|get_bit(); return v; }
    void start_huff(){
        for(int i=0;i<LH_N_CHAR;i++){ freq[i]=1; son[i]=i+LH_T; prnt[i+LH_T]=i; }
        int i=0,j=LH_N_CHAR;
        while(j<=LH_R){ freq[j]=freq[i]+freq[i+1]; son[j]=i; prnt[i]=prnt[i+1]=j; i+=2; j++; }
        freq[LH_T]=0xFFFF; prnt[LH_R]=0;
    }
    void reconst(){
        int i,j,k,m; j=0;
        for(i=0;i<LH_T;i++){ if(son[i]>=LH_T){ freq[j]=(freq[i]+1)>>1; son[j]=son[i]; j++; } }
        for(i=0,j=LH_N_CHAR;j<LH_T;i+=2,j++){
            int ff=freq[i]+freq[i+1]; freq[j]=ff; k=j-1; while(ff<freq[k]) k--; k++;
            for(m=j;m>k;m--) freq[m]=freq[m-1]; freq[k]=ff;
            for(m=j;m>k;m--) son[m]=son[m-1]; son[k]=i;
        }
        for(i=0;i<LH_T;i++){ k=son[i]; if(k>=LH_T) prnt[k]=i; else prnt[k]=prnt[k+1]=i; }
    }
    void update(int c){
        if(freq[LH_R]==LH_MAX_FREQ) reconst();
        c=prnt[c+LH_T];
        do {
            freq[c]++; int k=freq[c], l=c+1;
            if(k>freq[l]){
                while(k>freq[l+1]) l++;
                freq[c]=freq[l]; freq[l]=k;
                int ii=son[c]; prnt[ii]=l; if(ii<LH_T) prnt[ii+1]=l;
                int jj=son[l]; son[l]=ii; prnt[jj]=c; if(jj<LH_T) prnt[jj+1]=c;
                son[c]=jj; c=l;
            }
            c=prnt[c];
        } while(c!=0);
    }
    int decode_char(){ int c=son[LH_R]; while(c<LH_T) c=son[c+get_bit()]; c-=LH_T; update(c); return c; }
    int decode_position(){ int i=get_byte(); int c=lhuf_d_code[i]<<6; int j=lhuf_d_len[i]-2;
        while(j>0){ i=((i<<1)+get_bit())&0xFFFF; j--; } return c|(i&0x3F); }
};
} // namespace
// Skip-gate for the LHUF wrapper (PREPEND on func_8005B224). Returns 1 = skip the decode (and sets
// v0 = size like the real decoder). The three (dest,size) triples are RDRAM regions the recomp
// repurposes (overlay#1 / overlay#2->race heap / overlay#3->handle pool). BLACK-RACE ROOT CAUSE:
// overlay#3 (0x800E6E40, 0x85388) is the race PHYSICS overlay -- its rodata (T_FLT_800E6F98 normal
// scale, T_FLT_800E6FC4.. fallback vec) MUST be decoded over the menu string table before racing.
// XG2_ALLOW_OVL3 lets that decode through; default keeps the old skip until verified.
extern "C" int xg2_lhuf_gate(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    uint32_t d  = (uint32_t)ctx->r5;
    uint32_t sz = (uint32_t)ctx->r6;
    // DEFAULT ON (verified fix): set XG2_SKIP_OVL3 to restore the old skip for debugging only.
    static int allow3 = -1;
    if (allow3 < 0) allow3 = getenv("XG2_SKIP_OVL3") == nullptr;
    static int allow2 = -1;
    if (allow2 < 0) allow2 = getenv("XG2_SKIP_OVL2") == nullptr;
    // The code image is unpacked from the ROM at boot (xg2_on_init) without the overlays, so the game's
    // own overlay#1 decode has to run. XG2_SKIP_OVL1 restores the old skip.
    static int allow1 = -1;
    if (allow1 < 0) allow1 = getenv("XG2_SKIP_OVL1") == nullptr;
    bool skip = (d == 0x80096540u && sz == 0x1F080u && !allow1) ||
                (d == 0x800B55C0u && sz == 0x31880u && !allow2) ||
                (d == 0x800E6E40u && sz == 0x85388u && !allow3);
    bool ovl3 = (d == 0x800E6E40u && sz == 0x85388u);
    if (skip || ovl3) {
        printf("[lhuf-gate] %s dst=0x%08X sz=0x%X src=0x%08X\n",
               skip ? "SKIP" : "ALLOW", d, sz, (uint32_t)ctx->r4); fflush(stdout);
    }
    if (skip) { ctx->r2 = (gpr)(int32_t)sz; return 1; }
    return 0;
}

extern "C" void xg2_lhuf_decode(uint8_t* rdram, uint32_t src_n64, uint32_t dst_n64, uint32_t textsize){
    static LHuf s;
    uint32_t off = src_n64 & 0x1FFFFFFF;
    // WRITER-WATCH: catch any LHUF decode covering the corrupt physics-constant region
    if (dst_n64 <= 0x800E6F98u && 0x800E6F98u < dst_n64 + textsize) {
        printf("[WRITER-6F98] LHUF decode src=0x%08X -> dst=0x%08X len=0x%X (covers 0x800E6F98 at +0x%X)\n",
               src_n64, dst_n64, textsize, 0x800E6F98u - dst_n64); fflush(stdout); }
    // The game's LHUF reader treats the source as a CARTRIDGE (ROM) offset and DMAs it via PI — every
    // non-skipped LHUF src is a raw ROM offset (high bits 0), INCLUDING the race-scene assets at
    // off<8MB (e.g. 0x18F2E0). The old `off<8MB -> read RDRAM` heuristic read uninitialized RDRAM for
    // those and decoded 0x74 garbage over the race bundle -> race-init crash. Always read from ROM.
    { auto romspan = recomp::get_rom(); s.use_rom=1; s.rom=romspan.data()+off; s.comp_len=(uint32_t)(romspan.size()-off); }
    s.pos=0; s.buf=0; s.nbits=0;
    s.start_huff();
    memset(s.text, 0, LH_N);              // fill=0x00 (matches the game)
    int r = LH_N - LH_F;
    gpr dreg = (gpr)(int32_t)dst_n64;
    uint32_t outn = 0;
    while (outn < textsize) {
        int c = s.decode_char();
        if (c < 256) { MEM_B(outn, dreg) = (int8_t)c; outn++; s.text[r]=(uint8_t)c; r=(r+1)&(LH_N-1); }
        else {
            int pos = (r - s.decode_position() - 1) & (LH_N-1);
            int j = c - 255 + LH_THRESHOLD;
            for (int k=0;k<j;k++){ uint8_t cc=s.text[(pos+k)&(LH_N-1)]; MEM_B(outn, dreg)=(int8_t)cc; outn++; s.text[r]=cc; r=(r+1)&(LH_N-1); if(outn>=textsize) break; }
        }
    }
}

// WALL #3 FIX: XG2's asset LHUF/LZSS decompressor (func_8005B224) reads its compressed SOURCE
// (r4) as a raw RDRAM offset. Track assets live near the END of the 12MB ROM (offsets > 8MB),
// which fall outside the 8MB RDRAM -> the body reads zero -> output fills with 0x00010001 -> the
// game walks it as a linked list (bad next=0x00010001) -> WRITE crash. We stage the compressed
// bytes from the REAL ROM into a scratch RDRAM region (512KB above the game heap) and repoint r4,
// so the (otherwise-correct) recompiled decoder reads valid input. Only touches sources whose ROM
// offset is >= 8MB (the broken case); sub-8MB sources already land in valid RDRAM and are left alone.
extern "C" void xg2_watch_enable();  // arms the 0x8018089C guard page (defined far below)
extern "C" void xg2_stage_decompress_src(uint8_t* rdram, recomp_context* ctx) {
    uint32_t src = (uint32_t)ctx->r4;
    uint32_t off = src & 0x1FFFFFFFu;                 // physical ROM offset
    if (off < 0x800000u) return;                      // source already inside 8MB RDRAM -> leave as-is
    auto romspan = recomp::get_rom();
    if ((uint64_t)off >= romspan.size()) return;
    // The RDRAM buffer is 512MB (recomp::mem_size); the game only uses the low 8MB. Park the scratch
    // at 0x80800000 (just past the game's 8MB) so it can't collide with anything the game touches, and
    // copy the WHOLE rest of the ROM from the source (the compressed asset can't extend past ROM end).
    const uint32_t SCRATCH = 0x80800000u;
    uint32_t copy = (uint32_t)(romspan.size() - off);
    gpr d = (gpr)(int32_t)SCRATCH;
    for (uint32_t i = 0; i < copy; i++) MEM_B(i, d) = romspan[off + i];
    ctx->r4 = (gpr)(int32_t)SCRATCH;
    static int n = 0;
    uint32_t dest = (uint32_t)ctx->r5;
    if (dest == 0x800E6E40u) {
        // string-table asset: dump the staged source bytes at SCRATCH vs what we expect from ROM.
        printf("[strsrc] ROM off=0x%X copy=0x%X scratch[0..15]:", off, copy);
        for (int i = 0; i < 16; i++) printf(" %02X", (uint8_t)MEM_B(i, d));
        printf("\n[strsrc] romspan[off..+15]:        ");
        for (int i = 0; i < 16; i++) printf(" %02X", romspan[off + i]);
        printf("\n"); fflush(stdout);
    }
    if (++n <= 40) {
        printf("[xg2asset] staged ROM off=0x%X -> 0x%08X (src0x%X) DEST=0x%08X\n", off, SCRATCH, copy, dest);
        // If the dest is inside the handle-mgr pool (0x800E6E40..0x8016C1C8), dump the pool state so we
        // can see when/if the streamed asset overruns it. poolHead=*(0x801823DC); header=[size,next].
        if (dest >= 0x800E6E40u && dest < 0x8016C1C8u) {
            uint32_t ph = *(uint32_t*)(rdram + 0x1823DC);
            uint32_t d0 = *(uint32_t*)(rdram + (dest & 0x1FFFFFFF));
            uint32_t d1 = *(uint32_t*)(rdram + ((dest + 4) & 0x1FFFFFFF));
            printf("   [poolchk] poolHead=0x%08X destWords=%08X %08X\n", ph, d0, d1);
            if (ph >= 0x80000000u && ph < 0x80800000u)
                printf("   [poolchk] poolHead[size,next]=%08X %08X\n",
                       *(uint32_t*)(rdram + (ph & 0x1FFFFFFF)), *(uint32_t*)(rdram + ((ph + 4) & 0x1FFFFFFF)));
        }
        fflush(stdout);
    }
    // (wall#3 p2 0x8018089C auto-arm removed; the watch is now repointed to the pool header
    // 0x800ECFC0 and armed from the handle-alloc diag at the precise moment, see xg2_dbg_halloc.)
}

static uint8_t* g_rdram = nullptr;  // for the crash handler + diagnostics to map N64 addr -> host
extern "C" void xg2_watch_enable(); // arms the guard page on 0x8018089C (defined far below)

// Diagnostic: at the list-insert (func_8007DA18), catch a node whose ->next is a non-RAM garbage
// pointer (the wall-#3 part-2 crash). Log where the node lives + its fields so we can trace the
// source structure/asset that holds the unrelocated pointer.
// Diagnostic: at func_8007E734 (the list-append wrapper), dump the container object param_a0 and
// its head field (*(param_a0+0)). When that head is non-RAM garbage we found the corrupt container.
extern "C" void xg2_dbg_e734(uint8_t* rdram, recomp_context* ctx) {
    static int n = 0;
    uint32_t obj = (uint32_t)ctx->r4;
    if (obj < 0x80000000u || obj >= 0x80800000u) return;
    gpr g = (gpr)(int32_t)obj;
    uint32_t head = (uint32_t)MEM_W(0, g);
    if (head == 0 || head < 0x80000000u || head >= 0x80800000u) return;
    // head is a valid-range pointer; check whether what it points to is a real node
    // (node->next must also be RAM). If not, this container holds the corrupt head.
    gpr hg = (gpr)(int32_t)head;
    uint32_t hnext = (uint32_t)MEM_W(0, hg);
    if (hnext != 0 && (hnext < 0x80000000u || hnext >= 0x80800000u)) {
        if (n++ < 8) {
            printf("[e734] OBJ=0x%08X head(*+0)=0x%08X head->next=0x%08X | obj[0..5]=%08X %08X %08X %08X %08X %08X | a1=0x%08X a2=0x%08X ra=0x%08X\n",
                   obj, head, hnext,
                   (uint32_t)MEM_W(0,g),(uint32_t)MEM_W(4,g),(uint32_t)MEM_W(8,g),
                   (uint32_t)MEM_W(12,g),(uint32_t)MEM_W(16,g),(uint32_t)MEM_W(20,g),
                   (uint32_t)ctx->r5,(uint32_t)ctx->r6,(uint32_t)ctx->r31);
            fflush(stdout);
        }
    }
}

extern "C" void xg2_dbg_listins(uint8_t* rdram, recomp_context* ctx) {
    static int n = 0;
    uint32_t a0 = (uint32_t)ctx->r4;
    if (a0 < 0x80000000u || a0 >= 0x80800000u) { if(n++<12){printf("[listins] BADNODE a0=0x%08X (not RAM) a1=0x%08X\n",a0,(uint32_t)ctx->r5);fflush(stdout);} return; }
    gpr g = (gpr)(int32_t)a0;
    uint32_t nxt = (uint32_t)MEM_W(0, g), prv = (uint32_t)MEM_W(4, g);
    if (nxt != 0 && (nxt < 0x80000000u || nxt >= 0x80800000u)) {
        if (n++ < 12) {
            printf("[listins] node a0=0x%08X next=0x%08X prev=0x%08X a1=0x%08X | node[0..3]=%08X %08X %08X %08X\n",
                   a0, nxt, prv, (uint32_t)ctx->r5,
                   (uint32_t)MEM_W(0,g),(uint32_t)MEM_W(4,g),(uint32_t)MEM_W(8,g),(uint32_t)MEM_W(12,g));
            fflush(stdout);
        }
    }
}

// Diagnostic: walk the D_800952D0 timer/callback scheduler list at the top of func_80082900
// (which dispatches each node->handler at +8). We crash because some node's +8 == 0x800E6E40
// (the handle-pool base = garbage, not a function). Dump every node (addr, next@+0, self@+4,
// handler@+8, time@+0x10) so we can see WHICH node is bad and whether the list itself walked
// into the pool. Fires only when a bad handler is present (or the first 2 calls), then once more.
extern "C" void xg2_dbg_cblist(uint8_t* rdram, recomp_context* ctx) {
    static int calls = 0, dumped = 0;
    const uint32_t CODE_LO = 0x8004BA20u, CODE_HI = 0x8016C1C4u;
    auto inram = [](uint32_t a){ return a >= 0x80000000u && a < 0x80800000u; };
    uint32_t mgr = *(uint32_t*)(rdram + 0x952D0);          // D_800952D0 = manager struct ptr
    int wantdump = (calls++ < 2);
    if (!inram(mgr)) { if (calls <= 3) { printf("[cblist] mgr ptr=0x%08X (invalid)\n", mgr); fflush(stdout);} return; }
    uint32_t node = *(uint32_t*)(rdram + (mgr & 0x1FFFFFFF)); // manager+0 = head
    // first pass: scan for a bad handler without printing
    int bad = 0; uint32_t scan = node;
    for (int i = 0; i < 256 && inram(scan); i++) {
        uint32_t h = *(uint32_t*)(rdram + ((scan + 8) & 0x1FFFFFFF));
        if (h < CODE_LO || h >= CODE_HI) { bad = 1; break; }
        scan = *(uint32_t*)(rdram + (scan & 0x1FFFFFFF));
    }
    if (!bad && !wantdump) return;
    if (bad && dumped++ > 2) return;   // limit bad-dumps so we don't spam every frame
    printf("[cblist] call#%d mgr=0x%08X head=0x%08X bad=%d  mgr[+0x1C,+0x20,+0x44]=%08X %08X %08X\n",
           calls, mgr, node, bad,
           *(uint32_t*)(rdram+((mgr+0x1C)&0x1FFFFFFF)),
           *(uint32_t*)(rdram+((mgr+0x20)&0x1FFFFFFF)),
           *(uint32_t*)(rdram+((mgr+0x44)&0x1FFFFFFF)));
    uint32_t n2 = node;
    for (int i = 0; i < 64 && inram(n2); i++) {
        uint32_t nx = *(uint32_t*)(rdram + (n2 & 0x1FFFFFFF));
        uint32_t self = *(uint32_t*)(rdram + ((n2+4) & 0x1FFFFFFF));
        uint32_t h  = *(uint32_t*)(rdram + ((n2+8) & 0x1FFFFFFF));
        uint32_t tm = *(uint32_t*)(rdram + ((n2+0x10) & 0x1FFFFFFF));
        int badh = (h < CODE_LO || h >= CODE_HI);
        printf("   [%2d] node=0x%08X next=0x%08X self=0x%08X handler=0x%08X%s time=0x%08X\n",
               i, n2, nx, self, h, badh?" <<BAD":"", tm);
        if (nx == n2) { printf("   (self-loop, stop)\n"); break; }
        n2 = nx;
    }
    fflush(stdout);
}

// Diagnostic: catch the bad scheduler-node insertion. func_80086088(mgr=a0, node=a1) prepends
// node a1 to the D_800952D0 list. Real nodes live at ~0x8018xxxx; a node inside the primary-heap/
// handle-table region [0x800B55C0,0x800E6E40) or with an out-of-code handler(+8) is the wall#3 p4
// culprit. Dump the node + caller RA so we can see who allocates/registers it there.
extern "C" void xg2_dbg_cbinsert(uint8_t* rdram, recomp_context* ctx) {
    static int n = 0;
    const uint32_t CODE_LO = 0x8004BA20u, CODE_HI = 0x8016C1C4u;
    uint32_t mgr = (uint32_t)ctx->r4, node = (uint32_t)ctx->r5;
    if (node < 0x80000000u || node >= 0x80800000u) { if(n++<8){printf("[cbins] BADNODE node=0x%08X mgr=0x%08X ra=0x%08X\n",node,mgr,(uint32_t)ctx->r31);fflush(stdout);} return; }
    uint32_t h = *(uint32_t*)(rdram + ((node+8) & 0x1FFFFFFF));
    int inheap = (node >= 0x800B55C0u && node < 0x800E6E40u);
    int badh = (h < CODE_LO || h >= CODE_HI);
    if ((inheap || badh) && n++ < 12) {
        printf("[cbins] node=0x%08X handler=0x%08X%s%s mgr=0x%08X ra=0x%08X | node[0,4,8,0x10]=%08X %08X %08X %08X\n",
               node, h, inheap?" INHEAP":"", badh?" BADH":"", mgr, (uint32_t)ctx->r31,
               *(uint32_t*)(rdram+(node&0x1FFFFFFF)), *(uint32_t*)(rdram+((node+4)&0x1FFFFFFF)),
               h, *(uint32_t*)(rdram+((node+0x10)&0x1FFFFFFF)));
        fflush(stdout);
    }
}

// Diagnostic: func_800639B0 resolves handle->pointer: value = table[handle&0xFFFF].value, table at
// D_801823D0. The new crash: func_8009DC54 inits a struct array at a pointer that came from this
// resolve and is garbage (~0x100000000). Log handle, tableBase, entry, value + hmgr state whenever
// the resolved value is out of RAM (the bad case) or handle looks invalid (>=0x40 table entries).
extern "C" void xg2_dbg_hresolve(uint8_t* rdram, recomp_context* ctx) {
    static int n = 0;
    auto rd = [&](uint32_t a){ return *(uint32_t*)(rdram + (a & 0x1FFFFFFF)); };
    uint32_t h = (uint32_t)ctx->r4 & 0xFFFFu;
    uint32_t tb = rd(0x801823D0);
    uint32_t entry = tb + h*8;
    uint32_t val = (tb >= 0x80000000u && tb < 0x80800000u) ? rd(entry) : 0xBADBADu;
    int badval = (val < 0x80000000u || val >= 0x80800000u);   // includes NULL (0)
    if ((badval || h >= 0x40u) && n++ < 16) {
        uint32_t fh = rd(0x801823D4), ph = rd(0x801823DC);
        printf("[hresolve] handle=0x%X tableBase=0x%08X entry=0x%08X value=0x%08X%s | freeHandle=0x%08X poolHead=0x%08X ra=0x%08X\n",
               h, tb, entry, val, badval?" <<BAD":"", fh, ph, (uint32_t)ctx->r31);
        fflush(stdout);
    }
}

// Diagnostic: count handle-manager activity to find the handle leak. id0=func_80063730 (pool/handle
// alloc), id1=func_80063650 (handle-mgr init), id2=handle free (if found). The 63-entry table is
// exhausted (freeHandle=0); we need to see if alloc is called 63+ times (leak/loop) or init re-runs.
extern "C" void xg2_dbg_hcount(uint8_t* rdram, recomp_context* ctx, int id) {
    static int c[4] = {0,0,0,0};
    auto rd = [&](uint32_t a){ return *(uint32_t*)(rdram + (a & 0x1FFFFFFF)); };
    c[id]++;
    const char* nm = id==0?"ALLOC":id==1?"INIT":id==2?"FREE":"?";
    // print early ones + every 8th alloc + all inits/frees
    if (id!=0 || c[0]<=6 || (c[0]%8)==0) {
        uint32_t ph = rd(0x801823DC);
        uint32_t b0 = (ph>=0x80000000u&&ph<0x80800000u)?rd(ph):0xBAD;
        uint32_t b1 = (ph>=0x80000000u&&ph<0x80800000u)?rd(ph+4):0xBAD;
        printf("[hcount] %s #%d  freeHandle=0x%08X poolHead=0x%08X blk[size=0x%X,next=0x%08X] (a0=0x%X)\n",
               nm, c[id], rd(0x801823D4), ph, b0, b1, (uint32_t)ctx->r4);
        fflush(stdout);
    }
}
extern "C" void xg2_dbg_hinit (uint8_t* rdram, recomp_context* ctx){ xg2_dbg_hcount(rdram,ctx,1); }

// func_80063730 pool alloc: req rounded up to 16 (min 8). Walk the pool free list (head @0x801823DC,
// blocks [size@+0, next@+4]) and, if NO block fits req while handles ARE available, this call will
// return 0 -> NULL resolve -> crash. Dump the whole free list so we see the corruption (size=0 block).
extern "C" void xg2_dbg_halloc(uint8_t* rdram, recomp_context* ctx){
    static int n = 0;
    auto rd = [&](uint32_t a){ return *(uint32_t*)(rdram + (a & 0x1FFFFFFF)); };
    auto inram = [](uint32_t a){ return a >= 0x80000000u && a < 0x80800000u; };
    uint32_t a0 = (uint32_t)ctx->r4;
    uint32_t req = (a0 + 0xF) & ~0xFu; if (req < 8) req = 8;
    uint32_t fh = (rd(0x801823D4) >> 16) & 0xFFFFu;     // freeHandle (big-endian halfword)
    uint32_t blk = rd(0x801823DC);
    // Arm the write-watch on the pool header 0x800ECFC0 just before it's created: when poolHead is at
    // 0x800ECED0 (the block the next alloc splits, leaving the new header at 0x800ECFC0). Deterministic.
    // (old wall#3 p5 arm trigger disabled; watch now repointed to the bundle base, armed from xg2_f4ac_guard)
    int fits = 0, count = 0;
    uint32_t b = blk;
    for (int i = 0; i < 64 && inram(b); i++) { uint32_t s=rd(b); count++; if (s>=req){fits=1;break;} b=rd(b+4); }
    if (fh != 0 && !fits && n++ < 8) {
        printf("[halloc-FAIL] req=0x%X (a0=0x%X) freeHandle=%u poolHead=0x%08X blocks=%d -> NO FIT (will return 0)\n",
               req, a0, fh, blk, count);
        uint32_t w = blk;
        for (int i = 0; i < 12 && inram(w); i++) { printf("    blk[%d]=0x%08X size=0x%X next=0x%08X\n", i, w, rd(w), rd(w+4)); w = rd(w+4); }
        fflush(stdout);
    }
    xg2_dbg_hcount(rdram,ctx,0);
}

// Guard for func_8004F31C — the race-init scene-graph reachability mark-walk. It recursively
// indexes array[node] (node array @[s3+0x160]) then records[array[node]*12] (records @[s3+0x50])
// and sets flag 0x10. During race-init an asset is sometimes relocated/walked before its async
// load fully completes, leaving a garbage child index -> records[huge] -> wild deref crash
// (N64 addr 0x100000001). This replicates the function's three loads and returns 1 if any would
// land outside RDRAM, so the PREPEND can skip that (sub)node instead of crashing. Also logs the
// first few corrupt hits to characterize the corruption.
extern "C" int xg2_f31c_guard(uint8_t* rdram, recomp_context* ctx) {
    static int nlog = 0;
    auto inram = [](uint32_t a, uint32_t sz){ return a >= 0x80000000u && (uint64_t)a + sz <= 0x80800000ull; };
    auto hu = [&](uint32_t a)->uint32_t { return *(uint16_t*)(rdram + ((a & 0x1FFFFFFF) ^ 2)); };
    uint32_t s1 = (uint32_t)ctx->r4;   // record base
    uint32_t s0 = (uint32_t)ctx->r5;   // node pointer (walks the array)
    uint32_t s2 = (uint32_t)ctx->r6;   // node-array base
    if (!inram(s0, 2)) { if (nlog++ < 12) { printf("[f31c-guard] bad node ptr s0=0x%08X (s1=0x%08X s2=0x%08X)\n", s0, s1, s2); fflush(stdout); } return 1; }
    uint32_t nv = hu(s0);
    if (nv > 0xFDFF) return 0;          // function's own leaf early-out; let the body run normally
    uint32_t a0 = s2 + (nv << 1);
    if (!inram(a0, 2)) { if (nlog++ < 12) { printf("[f31c-guard] bad arr addr a0=0x%08X (s2=0x%08X nv=0x%X)\n", a0, s2, nv); fflush(stdout); } return 1; }
    uint32_t child = hu(a0);
    uint32_t ra = s1 + child * 12u;
    if (!inram(ra, 3)) { if (nlog++ < 12) { printf("[f31c-guard] CORRUPT child=0x%X -> rec=0x%08X (s1=0x%08X s2=0x%08X nv=0x%X)\n", child, ra, s1, s2, nv); fflush(stdout); } return 1; }
    return 0;
}

// Diagnostic + guard for func_8004F4AC — the scene-asset relocation/fixup pass that runs the F31C
// walk. Dumps the object's key fields so we can confirm the half-loaded-asset theory (record count
// [s3+0x58] and node array [s3+0x160] set, but record base [s3+0x50] NULL). Returns 1 to SKIP the
// fixup when the asset is inconsistent (count>0 but no records) so race-init can continue past it.
// Diagnostic: the primary bump allocator func_8004D4A8. Log the callback-manager alloc (req 0x24,
// from func_80097040) and its heap state, since it returns NULL in the race -> D_8018D328 NULL ->
// func_80097430 crash.
extern "C" void xg2_dbg_d4a8(uint8_t* rdram, recomp_context* ctx) {
    auto rd = [&](uint32_t a){ return *(uint32_t*)(rdram + (a & 0x1FFFFFFF)); };
    uint32_t req = (uint32_t)ctx->r4;
    if (req == 0x24u) {
        static int n = 0;
        if (n++ < 8) {
            printf("[d4a8] req=0x24 D00=0x%08X D04=0x%08X CF8=0x%08X ra=0x%08X\n",
                   rd(0x80090D00), rd(0x80090D04), rd(0x80090CF8), (uint32_t)ctx->r31);
            fflush(stdout);
        }
    }
}

// Guard for func_80097430 — iterates the callback-manager list at D_8018D328 via [D328+8] with no
// NULL check. In the race it's sometimes NULL/garbage -> deref crash. Log the value and skip if bad.
extern "C" int xg2_97430_guard(uint8_t* rdram, recomp_context* ctx) {
    auto rd = [&](uint32_t a){ return *(uint32_t*)(rdram + (a & 0x1FFFFFFF)); };
    auto wr = [&](uint32_t a, uint32_t v){ *(uint32_t*)(rdram + (a & 0x1FFFFFFF)) = v; };
    auto bad = [](uint32_t p){ return p < 0x80000000u || p >= 0x80800000u; };
    uint32_t mgr = rd(0x8018D328);
    static int n = 0;
    if (bad(mgr)) { if (n++ < 8) { printf("[97430] D_8018D328=0x%08X (invalid) -> skip\n", mgr); fflush(stdout); } return 1; }
    // Walk the singly-linked callback list (link at node+8, head at mgr+8) and truncate at the first
    // out-of-range node so the recompiled loop terminates cleanly instead of dereferencing garbage.
    uint32_t link = mgr + 8, node = rd(link); int steps = 0, trunc = 0;
    // One-shot dump of the callback chain: handler [node+0], next [node+8], flags(hu) [node+0x1C].
    { static int dumped = 0; if (!dumped) { dumped = 1;
        printf("[97430] mgr=0x%08X chain:\n", mgr);
        uint32_t nd = rd(mgr + 8); int i = 0;
        auto hu = [&](uint32_t a){ return *(uint16_t*)(rdram + ((a & 0x1FFFFFFF) ^ 2)); };
        while (nd != 0 && i < 24) {
            uint32_t h = bad(nd) ? 0xBADBAD : rd(nd + 0);
            uint32_t nx = bad(nd) ? 0xBADBAD : rd(nd + 8);
            uint32_t fl = bad(nd) ? 0xFFFF : hu(nd + 0x1C);
            printf("    [%d] node=0x%08X handler=0x%08X next=0x%08X flags=0x%04X\n", i, nd, h, nx, fl);
            if (bad(nd)) break;
            nd = nx; i++;
        }
        fflush(stdout);
    } }
    while (node != 0 && steps++ < 4096) {
        if (bad(node)) { wr(link, 0); trunc = 1; break; }
        link = node + 8; node = rd(link);
    }
    if (trunc && n++ < 8) { printf("[97430] truncated garbage callback node after %d steps (mgr=0x%08X)\n", steps, mgr); fflush(stdout); }
    return 0;
}

// Trace which callback handler corrupts the func_80097430 list. PREPENDed to each handler: on entry
// it walks the mgr list for any out-of-range node; if already corrupt, the PREVIOUS handler did it.
extern "C" void xg2_cb_trace(uint8_t* rdram, recomp_context* ctx, uint32_t handler) {
    // Trace every callback handler call (a0=node, a1=prev-link). The LAST line printed before the
    // func_80097430 crash names the handler that corrupted the list. Also flags when, walking the
    // whole mgr list at this entry, any node's next is already out of range (a prior handler did it).
    auto rd = [&](uint32_t a){ return *(uint32_t*)(rdram + (a & 0x1FFFFFFF)); };
    auto bad = [](uint32_t p){ return p < 0x80000000u || p >= 0x80800000u; };
    uint32_t a0 = (uint32_t)ctx->r4, a1 = (uint32_t)ctx->r5, mgr = rd(0x8018D328);
    int corrupt = 0, ci = -1; uint32_t cnode = 0;
    if (!bad(mgr)) { uint32_t nd = rd(mgr + 8); int i = 0; while (nd && i < 4096) { if (bad(nd)) { corrupt = 1; ci = i; cnode = nd; break; } nd = rd(nd + 8); i++; } }
    static int c = 0;
    if (corrupt || c++ < 2000) {
        printf("[cbtrace] h=0x%08X node=0x%08X prev=0x%08X next=0x%08X%s\n", handler, a0, a1,
               bad(a0) ? 0xBADBADu : rd(a0 + 8),
               corrupt ? "  <<< LIST ALREADY CORRUPT (prev handler did it)" : "");
        if (corrupt) printf("    corrupt node[%d]=0x%08X\n", ci, cnode);
        fflush(stdout);
    }
}

// Host-C replica of the scene point-location query (func_8004EE5C -> func_8004EC88), decompiled via
// m2c. Runs the EXACT algorithm on the same RDRAM to settle data-bug vs recomp-codegen-bug: if this
// replica terminates with a sane index but the recomp returns a wild one for the same coords, the
// recomp's codegen is at fault (and reimplementing it fixes the wild func_800F1604 start index). If
// this replica ALSO runs the sibling walk off the array, the node data itself is corrupt. Bounds-checked
// so it never crashes; returns the nearest visible node index, or a negative code on anomaly.
//   ret >= 0  : sane result index
//   -1 : pool not in RAM   -2 : ctx not ready   -3 : seed walk ran off array   -4 : descent ran off array
namespace {
struct PtLoc {
    uint8_t* rdram; uint32_t pool, mask4; int count; unsigned char visited[32]; int ranoff;
    uint32_t rd(uint32_t a){ return *(uint32_t*)(rdram + (a & 0x1FFFFFFF)); }
    uint32_t hu(uint32_t a){ return *(uint16_t*)(rdram + ((a & 0x1FFFFFFF) ^ 2)); }
    float rf(uint32_t a){ uint32_t w = rd(a); float f; memcpy(&f, &w, 4); return f; }
    int ok(int i){ if (i < 0 || i >= count) { ranoff = 1; return 0; } return 1; }
    uint32_t node(int i){ return pool + (uint32_t)(i * 0x38); }
    void descent(float* bestD, int* bestI, float x, float y, float z, int start, int depth){
        if (depth > 128 || !ok(start)) return;
        visited[(hu(node(start) + 0x16) & 0xF800) >> 11] = 1;
        int s0 = start;
        for (int iter = 0; iter < 65536; iter++) {
            if (!ok(s0)) return;
            uint32_t child = hu(node(s0) + 0x18);
            if (child != (uint32_t)s0 && ok((int)child) &&
                visited[(hu(node((int)child) + 0x16) & 0xF800) >> 11] == 0)
                descent(bestD, bestI, x, y, z, (int)child, depth + 1);
            if (!ok(s0)) return;
            if (hu(node(s0) + 0x16) & mask4) {
                float dx = x - rf(node(s0) + 0), dy = y - rf(node(s0) + 4), dz = z - rf(node(s0) + 8);
                float d2 = dx*dx + dy*dy + dz*dz;
                if (d2 < *bestD) { *bestD = d2; *bestI = s0; }
            }
            s0 += 1;
            if (!ok(s0)) return;
            uint32_t sib = hu(node(s0) + 0x18);
            if (sib == 0x8000) return;
            if (sib & 0x8000) s0 = (int)(sib & 0x7FFF);
            if (s0 == start) return;
        }
    }
};
}
// Returns the replica result and (via *steps) how the seed/descent went. mask = D_80091FD0.
static int xg2_ptloc_check(uint8_t* rdram, float x, float y, float z, int* outSeed, int* outCode) {
    PtLoc P; P.rdram = rdram; P.ranoff = 0;
    auto rd = [&](uint32_t a){ return *(uint32_t*)(rdram + (a & 0x1FFFFFFF)); };
    auto hu = [&](uint32_t a){ return *(uint16_t*)(rdram + ((a & 0x1FFFFFFF) ^ 2)); };
    uint32_t ctxp = rd(0x8017CCB8);
    if (ctxp < 0x80000000u || ctxp >= 0x80800000u) { *outCode = -2; return -2; }
    uint32_t scene = rd(ctxp + 8);
    P.pool = rd(scene + 0x38);
    if (P.pool < 0x80000000u || P.pool >= 0x80800000u) { *outCode = -1; return -1; }
    P.mask4 = rd(0x80091FD0) * 4;
    // bound nodes by the scene region (next alloc) so the replica's ok() catches runaway
    P.count = (int)((0x80800000u - P.pool) / 0x38); if (P.count > 200000) P.count = 200000;
    memset(P.visited, 0, sizeof P.visited);
    // seed (func_8004EE5C)
    int sp = 1;
    if (!(hu(P.node(0) + 0x50) & 0x8000)) {
        for (int g = 0; g < 65536; g++) {
            int t = sp + 1;
            if (!P.ok(sp)) break;
            if (hu(P.node(sp) + 0x12) != 0) {
                sp = t;
                if (P.ok(t) && !(hu(P.node(t) + 0x18) & 0x8000)) continue;
            }
            if (P.ok(sp) && (hu(P.node(sp) + 0x18) & 0x8000)) sp = 0;
            break;
        }
    } else sp = 0;
    *outSeed = sp;
    if (P.ranoff) { *outCode = -3; return sp; }
    float bestD = 1e30f; int bestI = sp;
    P.descent(&bestD, &bestI, x, y, z, sp, 0);
    *outCode = P.ranoff ? -4 : 0;
    return bestI;
}

// Log the id5 render/worker thread (func_800602A0) at entry: arg struct + its queue [arg+4] (should
// be &D_80174730, the RENDER queue that the main loop sends cmd 0x17 to) + sp (to map thread by stack).

// Log the render thread's view (func_800600D8 entry) of the render-phase + elapsed, to resolve why
// phase 2 never advances despite elapsed>=0x168 making func_800B1558 return 0. Runs on the id5 thread
// so it sees the SAME values the phase-2 transition uses (vs the monitor thread's sampling).
extern "C" void xg2_dbg_b1558(uint8_t* rdram, recomp_context* ctx) {
    static int n=0; if(n++%30) return;
    auto rd=[&](uint32_t a){return *(uint32_t*)(rdram+(a&0x1FFFFFFF));};
    int phase=(int)rd(0x80181E48), elapsed=(int)rd(0x80173D08)-(int)rd(0x80181E4C);
    printf("[b1558] render-thread view: phase(81E48)=%d elapsed=%d D73D08=%d D81E4C=%d\n",
           phase, elapsed, (int)rd(0x80173D08), (int)rd(0x80181E4C));
    // 1:1 HPOOL+OVERLAY DUMP (XG2_HPOOL_DUMP=1): ALWAYS-ON here so it fires regardless of XG2_NOFORCE.
    // Mirrors xg2_hpool.js (PJ64) so the two logs can be diffed 1:1. Throttled via a separate counter
    // so the b1558 outer throttle (every 30 frames) doesn't accidentally suppress the dump.
    static bool hpool_dump = getenv("XG2_HPOOL_DUMP") != nullptr;
    if (hpool_dump) {
        static int hd_n = 0;
        if ((hd_n++ & 3) == 0) {  // every 4th b1558 call = every 120 frames ~= 0.5/sec at 30fps
            auto F32 = [&](uint32_t a){ uint32_t w=rd(a); float f; memcpy(&f,&w,4); return f; };
            uint32_t pool = rd(0x801823DC), sz = rd(0x801823E0), freeH = rd(0x801823D4), tbl = rd(0x801823D0);
            printf("[hpool-dump] POOL_HEAD=0x%08X size=0x%X freeH=0x%08X tbl=0x%08X\n",
                   pool, sz, freeH, tbl);
            if (pool >= 0x80000000u && pool < 0x80800000u)
                printf("  pool[0..3]=%08X %08X %08X %08X\n",
                       rd(pool), rd(pool+4), rd(pool+8), rd(pool+12));
            // overlay floats (raw int + float) func_800F0600 (and its callers) read
            static const uint32_t OVF[] = {0x800E6F98,0x800E6F9C,0x800E6FA0,0x800E6F8C,0x800E6F90,0x800E6F94,
                                           0x800E7134,0x800E7138,0x800E713C,0x800E7140,0x800E7144,0x800E7148,0x800E714C};
            printf("  -- physics overlay floats (rodata) --\n");
            for (uint32_t a : OVF) printf("    0x%08X = 0x%08X (f=%g)\n", a, rd(a), (double)F32(a));
            // stream-asset dest area (cont.45 wall#3 region)
            uint32_t sd = rd(0x800EC400), s2 = rd(0x800EC404);
            printf("  -- stream-asset @0x800EC400: [0]=0x%08X [4]=0x%08X --\n", sd, s2);
            // bike surface vector + coll state
            uint32_t bike = 0x80170880u;
            printf("  -- bike+0x298 (SURFACE) = (f=%g, f=%g, f=%g) --\n",
                   (double)F32(bike+0x298), (double)F32(bike+0x29C), (double)F32(bike+0x2A0));
            // FIXED endianness: MEM_W byte-swaps; curTri is the LOWER 16 bits in HOST order
            uint32_t cs = rd(bike+0x3B0);
            int16_t curTri = (int16_t)(cs & 0xFFFF);
            printf("  -- bike+0x3B0..+0x3B7 = %08X %08X (curTri int16 = %d) --\n",
                   cs, rd(bike+0x3B4), (int)curTri);
        }
    }
    fflush(stdout);
}

extern "C" void xg2_dbg_id5arg(uint8_t* rdram, recomp_context* ctx) {
    auto rd = [&](uint32_t a){ return *(uint32_t*)(rdram + (a & 0x1FFFFFFF)); };
    uint32_t a0 = (uint32_t)ctx->r4, sp = (uint32_t)ctx->r29;
    static int n = 0; if (n++ >= 4) return;
    uint32_t q = (a0 >= 0x80000000u && a0 < 0x80800000u) ? rd(a0 + 4) : 0xBAD;
    printf("[id5arg] entry arg=0x%08X [arg+4](renderQ)=0x%08X sp=0x%08X | mem D_80181E40[4]=0x%08X\n",
           a0, q, sp, rd(0x80181E44));
    fflush(stdout);
}

// Log the id4 thread (func_800541C0) arg struct at entry: arg = a0 (= 0x8017CCC0), and the message
// queue it will osRecvMesg on = [arg+4] (set to &D_80174BD0 by func_800555D8 before the thread starts).
// If [arg+4] is NULL here, the queue setup didn't run / didn't take before the thread started.
extern "C" void xg2_dbg_id4arg(uint8_t* rdram, recomp_context* ctx) {
    auto rd = [&](uint32_t a){ return *(uint32_t*)(rdram + (a & 0x1FFFFFFF)); };
    uint32_t a0 = (uint32_t)ctx->r4;
    static int n = 0; if (n++ >= 4) return;
    uint32_t q = (a0 >= 0x80000000u && a0 < 0x80800000u) ? rd(a0 + 4) : 0xBAD;
    uint32_t q0 = (a0 >= 0x80000000u && a0 < 0x80800000u) ? rd(a0 + 0) : 0xBAD;
    printf("[id4arg] entry arg=0x%08X [arg+0]=0x%08X [arg+4](queue)=0x%08X\n", a0, q0, q);
    fflush(stdout);
}

// Guard+log for func_8010A2BC — a race object-render function (a0/a1/a2 = object/scene data). Crashes
// deep (+0xeab) on a NULL deref when race objects aren't set up. Log the args (are they NULL at entry?)
// and skip when a0 is out of RDRAM so the race render advances past un-set-up objects.
// Menu selection dispatcher @0x800C99F4: a0=ctx?, a1=menu struct ([a1+0xC]=item->mode table, stride 8),
// a2=case selector (<0x19, jtbl_800B6258). One case writes table[item].mode to D_80184580 (the game
// mode: 6=what our auto-nav launches, 0xE=real race). Dump the table + indices to map item -> mode.
extern "C" void xg2_menu_dump(uint8_t* rdram, recomp_context* ctx) {
    auto ok = [](uint32_t a){ return a >= 0x80000000u && a < 0x80800000u; };
    auto rd = [&](uint32_t a){ return *(uint32_t*)(rdram + (a & 0x1FFFFFFF)); };
    // AUTOPRESS companion: the scripted START+A pulses (xg2_osContGetReadData, XG2_AUTOPRESS=1) are
    // blind — they confirm whatever main-menu item is highlighted. Pin the main menu (static struct
    // 0x800E38B4, selected index +0x14) to item 0 = EXTREME CONTEST so unattended test runs always
    // take the race path. Only under XG2_AUTOPRESS; manual play is untouched.
    static bool autopress = getenv("XG2_AUTOPRESS") != nullptr;
    if (autopress && (uint32_t)ctx->r5 == 0x800E38B4u) {
        auto wr = [&](uint32_t a, uint32_t v){ *(uint32_t*)(rdram + (a & 0x1FFFFFFF)) = v; };
        uint32_t m0 = (uint32_t)ctx->r4;
        if (rd(0x800E38B4u + 0x14) != 0 || (ok(m0) && rd(m0 + 0x14) != 0)) {
            wr(0x800E38B4u + 0x14, 0);
            if (ok(m0)) wr(m0 + 0x14, 0);
            static int pf = 0;
            if (pf++ < 4) { printf("[menu] autopress: pinned main menu to item 0 (EXTREME CONTEST)\n"); fflush(stdout); }
        }
    }
    // Per-frame menu diagnostics: dump selection state (case/index/table) for debugging.
    static int n = 0;
    if (n >= 24) return;
    n++;
    uint32_t a0 = (uint32_t)ctx->r4, a1 = (uint32_t)ctx->r5, a2 = (uint32_t)ctx->r6;
    printf("[menu] case=%u a0=0x%08X a1=0x%08X", a2, a0, a1);
    if (ok(a0)) printf(" a0.idx(+14)=%d", (int)rd(a0 + 0x14));
    if (ok(a1)) {
        printf(" a1.idx(+14)=%d tbl(+C)=0x%08X", (int)rd(a1 + 0x14), rd(a1 + 0xC));
        uint32_t tbl = rd(a1 + 0xC);
        if (ok(tbl)) {
            printf(" entries:");
            for (int i = 0; i < 8; i++) {
                uint32_t mode = rd(tbl + i * 8), aux = rd(tbl + i * 8 + 4);
                if (mode > 0x40) break;  // past the table
                printf(" [%d]=0x%X/%08X", i, mode, aux);
            }
        }
    }
    printf("\n"); fflush(stdout);
}

extern "C" void func_8010AAC8(uint8_t* rdram, recomp_context* ctx);  // HUD/object-table init (recomp)
// Per-guard call counters for the deadlock hunt: an infinite loop in the id4 race-render body keeps
// calling the per-object render helpers, so whichever counter explodes between heartbeats localizes
// the loop (576fc = matrix*vector per transform, f02a4 = scene-graph node iterator, 10a2bc = HUD).
static std::atomic<unsigned long> g_c576fc{0}, g_c10a2bc{0}, g_cf02a4{0};

extern "C" int xg2_10a2bc_guard(uint8_t* rdram, recomp_context* ctx) {
    g_c10a2bc.fetch_add(1, std::memory_order_relaxed);
    auto ok = [](uint32_t a){ return a >= 0x80000000u && a < 0x80800000u; };
    auto rd = [&](uint32_t a){ return *(uint32_t*)(rdram + (a & 0x1FFFFFFF)); };
    uint32_t a0 = (uint32_t)ctx->r4, a1 = (uint32_t)ctx->r5, a2 = (uint32_t)ctx->r6;
    // Contest races can render from the persistent HUD layout list even after the
    // transient object table is cleared. Only skip when both structures are absent.
    uint32_t objTbl = rd(0x80168FAC);
    uint32_t layout = rd(0x80181EF8);
    if (objTbl == 0 && layout == 0) {
        // Extreme Contest mode 6 has a legitimate table-less HUD path inside
        // func_8010A2BC. Only the mode-E path requires the cloned layout/object
        // table, so do not suppress mode 6 just because those pointers are NULL.
        if (rd(0x80182EA8 + 0x16D8) == 6u) {
            static int raw = 0;
            if (raw++ < 3) { printf("[10a2bc] allowing original mode-6 HUD body with NULL layout/table\n"); fflush(stdout); }
            return 0;
        }
        static int m = 0;
        if (m++ < 3) { printf("[10a2bc] HUD data absent (objTbl/layout NULL, mode 0x%X) -> skipping HUD render\n", rd(0x80182EA8+0x16D8)); fflush(stdout); }
        return 1;
    }
    static int n = 0;
    if (n++ < 10) {
        printf("[10a2bc] a0=0x%08X a1=0x%08X a2=0x%08X\n", a0, a1, a2);
        // The crash path (.L8010B130) walks an object table at [0x80168FAC] (stride 8, entry = 2 ptrs)
        // + a struct D_80168F18 (flags at +4/+0x28/+0x4C, count?). Dump both to find the NULL.
        uint32_t tbl = rd(0x80168FAC);
        printf("[10a2bc] objTbl(80168FAC)=0x%08X F18.flags(+4,+28,+4C)=%d,%d,%d mode(82EA8+16D8)=0x%X mode2(84580)=0x%X\n",
               tbl, (int)rd(0x80168F18+4), (int)rd(0x80168F18+0x28), (int)rd(0x80168F18+0x4C),
               rd(0x80182EA8+0x16D8), rd(0x80184580));
        if (ok(tbl)) {
            for (int i = 0; i < 4; i++)
                printf("[10a2bc]   tbl[%d] = %08X %08X\n", i, rd(tbl+i*8), rd(tbl+i*8+4));
        }
        fflush(stdout);
    }
    if (!ok(a0)) return 1;
    return 0;
}

// Targeted HUD texture-path probe. This is intentionally separate from the global
// display-list histogram: it records only the HUD helpers and only when requested.
extern "C" void xg2_hudtex_trace(uint8_t* rdram, recomp_context* ctx, const char* tag) {
    static bool on = getenv("XG2_HUDTEX") != nullptr;
    static int n = 0;
    if (!on || n >= 40) return;
    auto rd = [&](uint32_t a) { return *(uint32_t*)(rdram + (a & 0x1FFFFFFFu)); };
    printf("[hudtex] #%d %-8s a0=%08X a1=%08X a2=%08X a3=%08X mode=%X layout=%08X obj=%08X state=%08X\n",
           n, tag, (uint32_t)ctx->r4, (uint32_t)ctx->r5, (uint32_t)ctx->r6, (uint32_t)ctx->r7,
           rd(0x80184580u), rd(0x80181EF8u), rd(0x80168FACu), rd(0x8017C968u));
    fflush(stdout);
    n++;
}

// Experimental HUD bridge: the real contest flow briefly uses config mode 0xE
// during race init, which is the gate that creates the HUD layout/object data.
// Keep this opt-in until racer setup is verified with the temporary promotion.
extern "C" void xg2_hudmode_bridge(uint8_t* rdram, recomp_context* ctx) {
    static bool on = getenv("XG2_HUDMODE") != nullptr;
    static bool armed = false;
    if (!on || armed) return;
    auto R = [&](uint32_t a) -> uint32_t& { return *(uint32_t*)(rdram + (a & 0x1FFFFFFFu)); };
    uint32_t cfg = 0x80182EA8u;
    if (R(0x80184580u) != 6u || R(cfg + 0x16D8u) != 6u) return;
    R(cfg + 0x16D8u) = 0xEu;
    armed = true;
    printf("[hudmode] cfg16D8 6 -> E before race init (main mode stays 6)\n");
    fflush(stdout);
}

extern "C" void xg2_hudmode_restore(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    static bool on = getenv("XG2_HUDMODE") != nullptr;
    static bool restored = false;
    if (!on || restored) return;
    auto R = [&](uint32_t a) { return *(uint32_t*)(rdram + (a & 0x1FFFFFFFu)); };
    uint32_t layout = R(0x80181EF8u), objTbl = R(0x80168FACu);
    if (layout == 0 && objTbl == 0) return;
    *(uint32_t*)(rdram + ((0x80182EA8u + 0x16D8u) & 0x1FFFFFFFu)) = 6u;
    restored = true;
    printf("[hudmode] restore cfg E -> 6 after HUD data layout=0x%08X objTbl=0x%08X\n", layout, objTbl);
    fflush(stdout);
}

// Guard for func_800576FC — a matrix(a0) x vector(a1) -> out(a2) multiply, called on every object
// transform in the race render. When an object/racer isn't set up, a0 (matrix ptr) is garbage and the
// lwc1 [a0+off] faults. Skip the multiply when any pointer is out of RDRAM so the race renders its
// valid objects instead of crashing on a bad one. (Guard-and-advance for the race-scene render.)
extern "C" int xg2_576fc_guard(uint8_t* rdram, recomp_context* ctx) {
    g_c576fc.fetch_add(1, std::memory_order_relaxed);
    auto ok = [](uint32_t a){ return a >= 0x80000000u && a < 0x80800000u; };
    uint32_t a0 = (uint32_t)ctx->r4, a1 = (uint32_t)ctx->r5, a2 = (uint32_t)ctx->r6;
    if (!ok(a0) || !ok(a1) || !ok(a2)) {
        static int n = 0;
        if (n++ < 12) { printf("[576fc] skip bad matrix-vec: mtx=0x%08X vec=0x%08X out=0x%08X\n", a0, a1, a2); fflush(stdout); }
        return 1;
    }
    return 0;
}

// Guard for func_8007CE48 — a ring-buffer/queue enqueue: buffer[(tail+count)%cap]=item, reading
// queue->unk8 first. In race-init the queue pointer (a0) is sometimes NULL (its owner wasn't created
// yet) -> read [NULL+8] crash. Log which queue/item and skip the enqueue (return -1 = "full/failed")
// so race-init can continue toward the loading screen. The 37 valid callers pass a real queue and fall
// through to the real body.
extern "C" int xg2_7ce48_guard(uint8_t* rdram, recomp_context* ctx) {
    uint32_t q = (uint32_t)ctx->r4;
    if (q < 0x80000000u || q >= 0x80800000u) {
        // Same recomp thread register-corruption as the recv path: the id4 dispatch sends the
        // "race ready" message to the main-thread queue = D_8017CCC0[0] (&D_80174708). Recover it from
        // memory so the send actually reaches the main loop (which gates the render), then run the body.
        auto rd = [&](uint32_t a){ return *(uint32_t*)(rdram + (a & 0x1FFFFFFF)); };
        uint32_t mainq = rd(0x8017CCC0);
        static int n = 0;
        if (n++ < 12) { printf("[7ce48] NULL queue recovered -> 0x%08X (D_8017CCC0[0]) item=0x%08X\n", mainq, (uint32_t)ctx->r5); fflush(stdout); }
        if (mainq >= 0x80000000u && mainq < 0x80800000u) { ctx->r4 = (gpr)(int32_t)mainq; return 0; }
        ctx->r2 = (gpr)(int32_t)-1;
        return 1;
    }
    return 0;
}

// Log the RECOMP's actual start index inside func_800F1604: var_s1 = (arg0 + arg0->unk2*2)->unk4.
// If this is wild, the bug is in the start computation (func_8004EE5C point-location); if it's sane
// but the walk still goes wild, the bug is in func_800F1604/func_800F02A4.
extern "C" void xg2_dbg_f1604start(uint8_t* rdram, recomp_context* ctx) {
    auto rd = [&](uint32_t a){ return *(uint32_t*)(rdram + (a & 0x1FFFFFFF)); };
    auto lh = [&](uint32_t a)->int32_t { return *(int16_t*)(rdram + ((a & 0x1FFFFFFF) ^ 2)); };
    uint32_t a0 = (uint32_t)ctx->r4, ctxp = rd(0x8017CCB8);
    if (ctxp < 0x80000000u || ctxp >= 0x80800000u) return;
    uint32_t sc = rd(ctxp + 8); if (sc < 0x80000000u || sc >= 0x80800000u) return;
    if (rd(sc + 0x38) != 0x802A3BF0u) return;           // only the race scene of interest
    if (a0 < 0x80000000u || a0 >= 0x80800000u) return;
    static int c = 0; if (c++ >= 16) return;
    int t2 = lh(a0 + 2);
    int start = lh(a0 + (uint32_t)(t2 * 2) + 4);
    printf("[f1604-start] arg0=0x%08X unk2=%d start_idx=%d\n", a0, t2, start);
    fflush(stdout);
}

// Dump the callback node a handler is about to process (a0=node), to see which embedded fields are
// garbage (handler@+0, flags@+0x1C, floats@+0xC/+0x10, +0x14, object ptrs@+0x24/+0x28).
extern "C" void xg2_dbg_cbnode(uint8_t* rdram, recomp_context* ctx) {
    auto rd = [&](uint32_t a){ return *(uint32_t*)(rdram + (a & 0x1FFFFFFF)); };
    uint32_t nd = (uint32_t)ctx->r4;
    static int c = 0;
    if (c++ < 6 && nd >= 0x80000000u && nd < 0x80800000u) {
        uint32_t ctxp = rd(0x8017CCB8);
        uint32_t inr = (ctxp >= 0x80000000u && ctxp < 0x80800000u);
        uint32_t sub = inr ? rd(ctxp + 8) : 0xBAD;
        uint32_t subr = (sub >= 0x80000000u && sub < 0x80800000u);
        printf("[cbnode] node=0x%08X +C=0x%08X +10=0x%08X +14=0x%08X | D_8017CCB8=0x%08X [+8]=0x%08X [[+8]+0x38]=0x%08X\n",
               nd, rd(nd+0xC), rd(nd+0x10), rd(nd+0x14), ctxp, sub, subr ? rd(sub+0x38) : 0xBADu);
        // differential: run the host-C point-location replica on this node's coords (x=+C,y=+10,z=+14)
        { float x,y,z; uint32_t wx=rd(nd+0xC),wy=rd(nd+0x10),wz=rd(nd+0x14);
          memcpy(&x,&wx,4); memcpy(&y,&wy,4); memcpy(&z,&wz,4);
          int seed=0, code=0; int idx = xg2_ptloc_check(rdram, x, y, z, &seed, &code);
          printf("[ptloc-replica] coords=(%.1f, %.1f, %.1f) seed=%d -> idx=%d code=%d%s\n",
                 x, y, z, seed, idx, code, code==0 ? "" : "  <<< ANOMALY (replica ran off / not ready)");
          fflush(stdout); }
        // one-shot: dump the scene struct header and the first records at [scene+0x38] (the pool that
        // func_800F1604 indexes with stride 56) to see whether they are valid graph nodes or garbage.
        static int dumped = 0;
        if (!dumped && subr) {
            dumped = 1;
            printf("[scene] base=0x%08X header:", sub);
            for (int k = 0; k < 24; k++) printf(" %08X", rd(sub + k*4));
            printf("\n");
            uint32_t pool = rd(sub + 0x38), cnt = rd(sub + 0x58);
            printf("[scene] pool([+0x38])=0x%08X count([+0x58])=%u  recbase([+0x50])=0x%08X nodeoff?([+0x160])=0x%08X\n",
                   pool, cnt, rd(sub + 0x50), rd(sub + 0x160));
            printf("[globals] D_80091FD0(mask)=0x%08X D_80091FCC=0x%08X D_8017C950(raceState)=0x%08X\n",
                   rd(0x80091FD0), rd(0x80091FCC), rd(0x8017C950));
            if (pool >= 0x80000000u && pool < 0x80800000u) {
                for (int r = 0; r < 4; r++) {
                    uint32_t rb = pool + r*56;
                    printf("[scene] rec[%d]@0x%08X:", r, rb);
                    for (int k = 0; k < 14; k++) printf(" %08X", rd(rb + k*4));
                    printf("\n");
                }
            }
            fflush(stdout);
        }
    }
}

// Guard for func_800F02A4 — the scene-graph child/sibling index iterator. It indexes the record pool
// at (a0=pool) + (a1=index)*56 and reads flag/link halfwords there to return the next node index, or
// -1 for "none". In the loading->race transition the pool sometimes holds an un-loaded record, so the
// iterator returns a WILD index that the caller (func_800F1604) then multiplies by 56 to fetch an
// object instance pointer (s2 via func_800F035C) -> ~84MB out-of-range pointer -> crash writing s2+0xC0.
// Every caller already tests the return against -1 (s7) and skips when it sees it, so: if the incoming
// index (or the record it points at) is out of range, return the function's own -1 sentinel. That makes
// the traversal terminate gracefully on a garbage record instead of synthesising a wild pointer. Valid
// indices (menus and well-formed race records) fall through and run the real body unchanged.
extern "C" int xg2_f02a4_guard(uint8_t* rdram, recomp_context* ctx) {
    g_cf02a4.fetch_add(1, std::memory_order_relaxed);
    auto rd = [&](uint32_t a){ return *(uint32_t*)(rdram + (a & 0x1FFFFFFF)); };
    auto inram = [](uint32_t a, uint32_t sz){ return a >= 0x80000000u && (uint64_t)a + sz <= 0x80800000ull; };
    uint32_t pool = (uint32_t)ctx->r4;
    int32_t  idx  = (int32_t)ctx->r5;
    // derive the current scene's record count for an upper bound (best-effort; 0 = unknown -> skip it)
    uint32_t count = 0, meshbase = 0, ctxp = rd(0x8017CCB8);
    if (inram(ctxp, 4)) { uint32_t sc = rd(ctxp + 8); if (inram(sc, 0x5C)) { count = rd(sc + 0x58); meshbase = rd(sc + 0x38); } }
    uint32_t rec = pool + (uint32_t)(idx * 56);          // record this index points at
    // The count bound (sc+0x58) is the SCENE-GRAPH record count -- it does NOT apply to func_800F02A4's
    // OTHER caller, the per-frame COLLISION WALK (func_800F1604), where pool = the collision mesh
    // (sc+0x38) and idx is a TRIANGLE index that legitimately ranges over the whole track. Applying the
    // scene count there falsely flagged high-index triangles/shortcut sections as "wild" -> the walk got
    // a -1 neighbor -> treated the spot as a track boundary -> FALSE "off road" mid-track. So skip the
    // count bound when the pool is the collision mesh; keep only the RDRAM-range check (crash safety),
    // which alone prevents the original wild-pointer crash for both callers.
    bool is_collision_mesh = (meshbase != 0 && pool == meshbase);
    int wild = (!is_collision_mesh && count && idx >= 0 && (uint32_t)idx >= count) || !inram(rec + 0x50, 2);
    if (wild) {
        ctx->r2 = (gpr)(int32_t)-1;                       // the function's own "no node" sentinel
        static int n = 0;
        if (n++ < 16) {
            printf("[f02a4-guard] wild idx=%d count=%u pool=0x%08X rec=0x%08X -> return -1 (ra=0x%08X)\n",
                   idx, count, pool, rec, (uint32_t)ctx->r31);
            fflush(stdout);
        }
        return 1;
    }
    // CYCLE-BREAK: the scene-graph node links can form a cycle (sibling/child index points back to an
    // already-visited node), so the walk in func_800F1604 never reaches the -1 terminator and loops
    // forever -- freezing the cooperative core (this is the loading->race deadlock). Detect it by
    // capping the number of iterator calls WITHIN A SINGLE game frame: the render frame counter
    // D_80173D08 advances once per frame, and a legitimate per-frame total walk is a few thousand
    // nodes; a cycle blows past. When the loop is stuck the frame counter is frozen too, so the cap
    // keeps climbing and fires, breaking the walk and letting the frame complete.
    {
        // Cap iterator calls within one game frame; a legitimate per-frame walk is a few thousand
        // nodes, a cycle blows past. Reset on render-frame change (D_80173D08). When a genuine infinite
        // walk stalls the frame, the frame counter is frozen too, so iters climbs past the cap and
        // fires, breaking the walk so the frame can complete. (Proven cont.25 form; the visited-set
        // cycle diagnostic was removed -- it poisoned walks once a frame froze.)
        // PER-WALK cap (primary): break a single runaway walk fast so it can't stall the frame -> the
        // fix for the intermittent X-bridge deadlock. g_walk_hops is reset in xg2_walkgate at each walk.
        extern thread_local long g_walk_hops;
        if (++g_walk_hops > 3000) {
            ctx->r2 = (gpr)(int32_t)-1;
            static int n = 0;
            if (n++ < 8) { printf("[f02a4-guard] PER-WALK cap hit (%ld hops) idx=%d -> break this walk\n", g_walk_hops, idx); fflush(stdout); }
            return 1;
        }
        // PER-FRAME cap (backstop, kept): total across all walks in a frame.
        static uint32_t last_frame = 0; static unsigned long iters = 0;
        uint32_t frame = rd(0x80173D08);
        if (frame != last_frame) { last_frame = frame; iters = 0; }
        if (++iters > 120000) {
            ctx->r2 = (gpr)(int32_t)-1;
            static int n = 0;
            if (n++ < 8) { printf("[f02a4-guard] CYCLE cap hit (%lu iters/frame) idx=%d -> break walk\n", iters, idx); fflush(stdout); }
            return 1;
        }
    }
    return 0;
}

// func_800FC670(arg0,...) is a race-update physics step: it reads arg0->unk44/unk4C/unk50/unk174 and
// accumulates forces. When arg0 is NULL/uninitialized (an object not set up) it faults on arg0->unk50
// (READ at 0x80000050). Skip the step when arg0 is out of RDRAM -- guard-and-advance so the race update
// keeps running past the unbuilt object instead of crashing (the crash was ending the race at ~frame 1109).
extern "C" int xg2_fc670_guard(uint8_t* rdram, recomp_context* ctx) {
    uint32_t a0 = (uint32_t)ctx->r4;
    if (a0 < 0x80000000u || a0 >= 0x80800000u) {
        static int n = 0;
        if (n++ < 8) { printf("[fc670] skip: arg0=0x%08X not in RDRAM (uninit object)\n", a0); fflush(stdout); }
        return 1;
    }
    return 0;
}

// Guard for func_80137228 -- chase-camera / per-object transform build, called from the camera
// dispatcher (func_80097F10). It writes to arg0+0x228+0x71 (= +0x299) when building the per-object
// transform block. When arg0 is NULL/uninitialized (a racer/object not yet set up by race-init,
// which happens routinely in our recomp because race-init aborts early) the write faults and
// kills the render thread -- leaving the camera + HUD blank and the race "stuck" forever.
// xg2_camfix scrubbing the GLOBAL chase-camera fields isn't enough because func_80137228 reads/
// writes the per-object chase block at +0x200..+0x300, which camfix leaves alone. Skip the build
// when arg0 is out of RDRAM so the camera dispatcher advances past the unbuilt object (mirrors
// xg2_fc670_guard and xg2_576fc_guard which fixed the same symptom for adjacent callers).
extern "C" int xg2_137228_guard(uint8_t* rdram, recomp_context* ctx) {
    uint32_t a0 = (uint32_t)ctx->r4;
    if (a0 < 0x80000000u || a0 >= 0x80800000u) {
        static int n = 0;
        if (n++ < 8) { printf("[137228] skip bad object ptr: a0=0x%08X (per-obj transform build -> advance past unbuilt obj)\n", a0); fflush(stdout); }
        return 1;
    }
    return 0;
}

// Force racer0's transform block (0x00..0x48) to the known-good start-line values when the position is
// invalid (NaN/near-zero). Called at RENDER time (PREPEND on func_8006D1EC, after the physics has run
// and NaN'd the racer) so the 3D scene render + camera-build read a finite transform instead of NaN.
// Test: if the DL histogram then shows matrices+triangles (was mtx=0 tris=22), the NaN racer was
// gating the whole 3D scene render.
extern "C" void xg2_force_racer(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    static const float good[19] = {
        6887.8f, 1184.6f, 6452.9f, -0.0f,
        6932.2f, 1191.5f, 6494.4f,
        6843.4f, 1177.7f, 6411.3f,
        6932.2f, 1191.5f, 6494.4f,
        6843.4f, 1177.7f, 6411.3f,
        0.0f, 1.0f, 0.0f };
    // Force UNCONDITIONALLY every render frame: the physics re-NaNs the racer each frame, and the 3D
    // scene render bails on a NaN racer (empty DL). Forcing the transform every render keeps the racer
    // valid so the track renders continuously (bike parked at the start line). USER CONFIRMED: with the
    // conditional version the track appeared for one frame then vanished when the force stopped firing.
    // (DEFAULT FLIPPED 2026-07-07) Force the racer to a parked pose -- a band-aid from when race
    // physics NaN'd every frame (pre black-race fix). Physics is HEALTHY now, so this force FIGHTS the
    // live game (bike pinned/bouncing at the parked pose, race never progresses, empty scene DLs).
    // Now opt-in via XG2_FORCE=1 for debugging only.
    static bool doforce = getenv("XG2_FORCE") != nullptr;
    if (!doforce) return;
    auto isnan_f = [](uint32_t w){ return (w & 0x7F800000u) == 0x7F800000u && (w & 0x007FFFFFu) != 0; };
    uint32_t bike = 0x80170880u;
    uint32_t* bw = (uint32_t*)(rdram + (bike & 0x1FFFFFFF));
    float* f = (float*)bw;
    for (int i = 0; i < 19; i++) f[i] = good[i];
    // The camera couples to bike VELOCITY (+0xB8..+0xE4) and the physics NaN's those too; scrub the whole
    // bike struct's remaining NaN fields -> 0 so nothing NaN can propagate into the camera this frame.
    for (int i = 19; i < (int)(0x668/4); i++) if (isnan_f(bw[i])) bw[i] = 0;
    // BASISPIN (always-on): the chase cam reads the bike's forward/right/up basis (bike+0xB8..+0xD8)
    // to build the view matrix. If any of those floats are NaN or 0 (the real game keeps them 0 when
    // parked per PJ64 ref), the chase cam normalize() -> NaN -> degenerate view -> black. Override with
    // a valid orthogonal identity basis (Right=(1,0,0), Up=(0,1,0), Fwd=(0,0,1)) so the math always has
    // non-zero finite inputs. Costs 9 float writes/render. Disable with XG2_NOBASIS=1.
    static bool nobasis = getenv("XG2_NOBASIS") != nullptr;
    if (!nobasis) {
        static const float basis[9] = {
            1.0f, 0.0f, 0.0f,   // +0xB8: Right
            0.0f, 1.0f, 0.0f,   // +0xC4: Up
            0.0f, 0.0f, 1.0f }; // +0xD0: Forward
        uint32_t* bw2 = (uint32_t*)(rdram + (bike & 0x1FFFFFFF));
        for (int i = 0; i < 9; i++) bw2[0xB8/4 + i] = *(const uint32_t*)&basis[i];
    }
    static int n = 0;

    // --- CAMERA sticky-NaN fix ---------------------------------------------------------------
    // The chase camera runs a spring integrator (vel += (want-eye)*0.043; eye += vel; vel *= 0.8) and
    // couples to bike velocity. NaN is sticky through +=/*= : once eye/vel went NaN, the spring NEVER
    // recovers (NaN+anything=NaN), so the view matrix stays NaN and the 3D world projects to nothing
    // (black) even though geometry is submitted (the 2D intro has no camera -> renders fine). Zeroing the
    // camera is WRONG: a zero eye/tgt/up makes the view-matrix build degenerate (normalize(0)=NaN again).
    // So FORCE the camera to a known-good chase pose (captured from the first valid frame) every render,
    // matching the parked bike; then the game builds a finite view matrix and the track renders. (Static
    // camera for now -- the real fix is stopping the physics NaN at its source so the cam can move.)
    static const float cam_good[12] = {
        6659.0f, 885.4f, 6241.0f,     // eye
        6893.8f, 1254.1f, 6458.5f,    // target / look-at (bike center + lift)
        0.17f,  1.95f,  0.16f,        // up (game keeps it non-unit; its matrix build normalizes)
        0.0f,   0.0f,   0.0f };       // eye velocity
    // XG2_LETINTRO: test the user's hypothesis that the start-line fly-around camera animation isn't
    // launching (skipped by auto-input) -> camera never initialized -> NaN/black. In this mode DON'T
    // force the camera at all; just OBSERVE it (eye every ~1s) so we can see whether it animates when
    // the intro isn't skipped. Combined with the input change in xg2_get_input (stop auto-input once the
    // race scene loads), this lets the natural intro run.
    static bool letintro = getenv("XG2_LETINTRO") != nullptr;
    // XG2_FLYCAM: skip the per-bike view-object write so the host fly-cam can
    // drive the view independent of xg2_force_racer's parked-pose default.
    // XG2_FLYCAM: skip the per-bike view-object write so the host fly-cam can drive
    // the view independent of xg2_force_racer's parked-pose default. The fly-cam writes
    // the GLOBAL chase camera at 0x80090EA0 (see xg2_flycam PREPEND on func_80097F10).
    static bool g_flycam_active = getenv("XG2_FLYCAM") != nullptr;
    uint32_t camp = 0;
    if (!g_flycam_active) {
        camp = *(uint32_t*)(rdram + ((bike + 0x568u) & 0x1FFFFFFF));   // camera back-pointer
        if (camp >= 0x80000000u && camp < 0x80800000u) {
        uint32_t* c = (uint32_t*)(rdram + (camp & 0x1FFFFFFF));
        float* cf = (float*)c;
        bool was_nan = isnan_f(c[0]);
        if (letintro) {
            static int m = 0;
            if ((m++ % 30) == 0)   // ~ every 30 render frames: watch the camera move (fly-around) or die
                printf("[cam-watch] eye=(%.1f,%.1f,%.1f) tgt=(%.1f,%.1f,%.1f) nan=%d\n",
                       cf[0], cf[1], cf[2], cf[3], cf[4], cf[5], (int)was_nan);
        } else {
            for (int i = 0; i < 12; i++) cf[i] = cam_good[i];       // force eye/target/up/vel valid
            for (int i = 12; i < (int)(0x228/4); i++) if (isnan_f(c[i])) c[i] = 0;
            if (n < 4) printf("[force-cam] camp=%08X was_nan=%d forced eye/tgt/up, \n", camp, (int)was_nan);
        }
        } else if (n < 4) {
            printf("[force-cam] bike+0x568 = %08X (not a camera ptr)\n", camp);
        }
    }

    if (n++ < 4) { printf("[force-racer] render-time: forced racer0 transform + camera to start line\n"); fflush(stdout); }
}
// PIVOT-C (Y-clamp): after func_80097F10 (camera dispatcher) has built the eye position, clamp
// eye.Y to [bike.Y-100, bike.Y+1500] so the camera can never dip below the track regardless of
// which ribbon segment the camera's collision walk landed on. This is a safety net, not a root-cause
// fix for the ribbon-data cross-rail issue. Gated behind XG2_CAMCLAMP=1 for bisective testing.
// Hooked via PREPEND on func_8006D1EC (runs after camera dispatch, before DL build).
extern "C" void xg2_camclamp(uint8_t* rdram, recomp_context* ctx) {

    (void)ctx;
    if (!g_xg2_cam_enabled.load()) return;
    auto R = [&](uint32_t a){ return *(uint32_t*)(rdram + (a & 0x1FFFFFFF)); };
    auto FF = [&](uint32_t a)->float { uint32_t w = R(a); float f; memcpy(&f, &w, 4); return f; };
    auto isNaN = [](uint32_t w){ return (w & 0x7F800000u) == 0x7F800000u && (w & 0x007FFFFFu) != 0; };
    uint32_t eye_addr = 0x80090EA0u;
    uint32_t bike_addr = 0x80170880u;
    float eye[3] = { FF(eye_addr), FF(eye_addr + 4), FF(eye_addr + 8) };
    float bike[3] = { FF(bike_addr), FF(bike_addr + 4), FF(bike_addr + 8) };
    float up[3] = { FF(bike_addr + 0x40), FF(bike_addr + 0x44), FF(bike_addr + 0x48) };
    float upLen = sqrtf(up[0]*up[0] + up[1]*up[1] + up[2]*up[2]);
    if (!(upLen > 0.25f && upLen < 4.0f)) { up[0] = 0.0f; up[1] = 1.0f; up[2] = 0.0f; upLen = 1.0f; }
    up[0] /= upLen; up[1] /= upLen; up[2] /= upLen;
    g_xg2_cam_eye[0].store(eye[0]); g_xg2_cam_eye[1].store(eye[1]); g_xg2_cam_eye[2].store(eye[2]);
    g_xg2_cam_bike[0].store(bike[0]); g_xg2_cam_bike[1].store(bike[1]); g_xg2_cam_bike[2].store(bike[2]);
    g_xg2_cam_up[0].store(up[0]); g_xg2_cam_up[1].store(up[1]); g_xg2_cam_up[2].store(up[2]);
    // Only clamp during racing (phase 0); skip NaN/zero bike (not yet on track).
    if (R(0x80181E48) != 0u) return;
    if (isNaN(R(eye_addr)) || isNaN(R(eye_addr + 4)) || isNaN(R(eye_addr + 8)) ||
        isNaN(R(bike_addr)) || isNaN(R(bike_addr + 4)) || isNaN(R(bike_addr + 8))) return;
    if (bike[1] < 1.0f) return;
    float floor = g_xg2_cam_floor.load();
    float rel[3] = { eye[0] - bike[0], eye[1] - bike[1], eye[2] - bike[2] };
    // On steeply banked tunnel sections the bike's local up vector points into the
    // wall/side rail. Using it as a camera height axis creates false "below floor"
    // hits and can shove the eye thousands of units sideways. World Y is stable for
    // this safety check; XG2_CAMUPFLOOR=1 preserves the old local-up experiment.
    bool useUpFloor = getenv("XG2_CAMUPFLOOR") != nullptr && getenv("XG2_CAMUPFLOOR")[0] != '0';
    float height = useUpFloor ? (rel[0]*up[0] + rel[1]*up[1] + rel[2]*up[2]) : rel[1];
    // Use world-Y on ordinary track, but use the bike's local-up axis on steep
    // road. The latter follows the actual road normal through vertical sections
    // instead of allowing the eye to fall beneath a rotated road plane.
    bool steepRoad = up[1] <= g_xg2_cam_steep_threshold.load();
    bool floorApplies = true;
    if (steepRoad && !useUpFloor)
        height = rel[0]*up[0] + rel[1]*up[1] + rel[2]*up[2];
    g_xg2_cam_local_height.store(rel[0]*up[0] + rel[1]*up[1] + rel[2]*up[2]);
    g_xg2_cam_world_height.store(rel[1]);
    if (floorApplies && height < floor) {
        static int n_lo = 0;
        if (n_lo++ < 12 || (n_lo % 60) == 0)
            printf("[camfloor] eye-bike %s=%.0f < %.0f -> push camera by %.0f (fire#%d)\n",
                   useUpFloor ? "along-up" : "world-Y", height, floor, floor - height, n_lo), fflush(stdout);
        float push = floor - height;
        for (int i = 0; i < 3; i++) {
            float v = eye[i] + (useUpFloor ? up[i] : (i == 1 ? 1.0f : 0.0f)) * push;
            *(uint32_t*)(rdram + ((eye_addr + (uint32_t)i * 4u) & 0x1FFFFFFF)) = *(uint32_t*)&v;
        }
    }
    float eyeY = FF(eye_addr + 4);
    float hi = bike[1] + 1500.0f;
    if (up[1] > 0.75f && eyeY > hi) {
        static int n_hi = 0;
        if (n_hi++ < 4 || (n_hi % 60) == 0)
            printf("[camfloor] world-Y runaway %.0f > %.0f -> clamp (fire#%d)\n", eyeY, hi, n_hi), fflush(stdout);
        *(uint32_t*)(rdram + ((eye_addr + 4u) & 0x1FFFFFFF)) = *(uint32_t*)&hi;
    }
}

// The chase camera calls the shared track collision walker from 0x80098FF8.
// Some track cells contain a cyclic/malformed object list, and the original
// walker has no iteration bound. Bypass it only at this call site; the camera
// still builds and smooths its normal chase pose, while physics stays faithful.
extern "C" int xg2_camnoceil(uint8_t* rdram, recomp_context* ctx) {
    // The generated call wrapper does not preserve the MIPS return PC in r31
    // consistently. The chase call is identifiable from its decompiled ABI:
    // radius 50 and the result scratch block at caller stack + 0xB0.
    uint32_t sp = (uint32_t)ctx->r29;
    if ((uint32_t)ctx->r6 != 0x32u || (uint32_t)ctx->r7 != sp + 0xB0u) return 0;
    static bool on = getenv("XG2_CAMCOLLIDE") == nullptr;
    if (!on) return 0;

    auto valid = [](uint32_t a) { return a >= 0x80000000u && a < 0x80800000u; };
    auto F = [&](uint32_t a) -> float {
        uint32_t w = *(uint32_t*)(rdram + (a & 0x1FFFFFFFu));
        float f; memcpy(&f, &w, sizeof(f)); return f;
    };
    auto W = [&](uint32_t a, float f) {
        uint32_t w; memcpy(&w, &f, sizeof(w));
        *(uint32_t*)(rdram + (a & 0x1FFFFFFFu)) = w;
    };

    uint32_t out = (uint32_t)ctx->r4;
    if (!valid(out)) return 0;
    // Evidence-only probe for the camera collision input.  The normal game uses a
    // separate route/collision structure here, not the visible RT64 draw meshes.
    // Keep this bounded because this call can occur many times per frame.
    static bool probe = getenv("XG2_CAMCOLLDBG") != nullptr;
    static unsigned probe_n = 0;
    if (probe && (probe_n < 120 || (probe_n % 300) == 0)) {
        auto U = [&](uint32_t a) -> uint32_t {
            return *(uint32_t*)(rdram + (a & 0x1FFFFFFFu));
        };
        auto H = [&](uint32_t a) -> uint16_t {
            return *(uint16_t*)(rdram + ((a & 0x1FFFFFFFu) ^ 2u));
        };
        auto P = [&](uint32_t a) -> bool { return valid(a); };
        auto V = [&](uint32_t a) -> float {
            uint32_t w = U(a); float f; memcpy(&f, &w, sizeof(f)); return f;
        };
        uint32_t cb = U(0x8017CCB8u);
        uint32_t scene = P(cb) ? U(cb + 8u) : 0;
        uint32_t mesh = P(scene) ? U(scene + 0x38u) : 0;
        uint32_t count = P(scene) ? U(scene + 0x58u) : 0;
        uint32_t phase = U(0x80181E48u);
        printf("[camcoll-probe] #%u phase=%u out=%08X a5=%08X a6=%08X a7=%08X "
               "eye=(%.0f,%.0f,%.0f) bike=(%.0f,%.0f,%.0f) "
               "camstate=84:%u/%u bike=84:%u/%u D8017CCB8=%08X scene=%08X mesh=%08X count=%u\n",
               probe_n, phase, out, (uint32_t)ctx->r5, (uint32_t)ctx->r6, (uint32_t)ctx->r7,
               V(0x80090EA0u), V(0x80090EA4u), V(0x80090EA8u),
               V(0x80170880u), V(0x80170884u), V(0x80170888u),
               (unsigned)H(0x80090FECu + 0x84u), (unsigned)H(0x80090FECu + 0x86u),
               (unsigned)H(0x80170C30u + 0x84u), (unsigned)H(0x80170C30u + 0x86u),
               cb, scene, mesh, count);
        fflush(stdout);
    }
    ++probe_n;
    // The chase caller consumes only the returned displacement vector.
    W(out, 0.0f); W(out + 4, 0.0f); W(out + 8, 0.0f);
    static int n = 0;
    if (n++ < 4 || n % 900 == 0) {
        printf("[camcollision] bypassed unbounded chase collision walk (call#%d)\n", n);
        fflush(stdout);
    }
    return 1;
}


// PHYSICS NaN BISECTION: PREPEND'd to each physics sub-function (with a distinct tag) so that, within a
// single race frame, the log shows the call order and the bike's pos/vel NaN state at each boundary. The
// FIRST tag where pos or vel flips 0->1 localizes where the NaN is born (in the previous call). Only logs
// while the race is active (bike placed on track or already NaN), capped so it doesn't flood. Run with
// XG2_NOFORCE=1 so my scrub/force doesn't reset the bike mid-frame and mask the propagation.
// BIKE INIT FIX (PREPEND on func_800F3F74, the race frame-updater that runs BEFORE the per-frame
// physics sub-steps). Diagnosis: the racer struct (0x80170880, stride 0x668) has ~24 fields left at
// the game-written sentinel 0xFFFFFFFF (-1) -- a "not yet initialized" marker that a rushed/skipped
// race-setup step never replaced. RDRAM is zero-initialized (VirtualAlloc), so on real hardware
// (zeroed .bss) these would read 0; here they read -1 = NaN as float, and the first physics step
// consumes them and poisons the racer POSITION -> NaN -> dead chase camera -> black world.
// FIX: at frame start (before physics), zero ONLY the exact 0xFFFFFFFF sentinel words (surgical --
// leaves every computed value untouched), for the first few seconds of racing. This is the value a
// zeroed-.bss console would have provided. Env XG2_BIKEINIT enables; run with XG2_NOFORCE=1 so the
// old transform-forcing band-aid is off and physics runs naturally.
extern "C" void xg2_bikeinit(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    static bool on = getenv("XG2_BIKEINIT") != nullptr;
    if (!on) return;
    auto R = [&](uint32_t a)->uint32_t { return *(uint32_t*)(rdram + (a & 0x1FFFFFFF)); };
    int rc = (int)R(0x80173C28); if (rc < 1) return; if (rc > 12) rc = 12;   // only once a race has racers
    // FREEZE-CONFIRM mode (XG2_FREEZE): snapshot the racer struct(s) while the fly-around (phase 2) has
    // them VALID, then re-apply that snapshot every physics frame in racing (phase 0) so the bike is
    // NEVER NaN -> the chase camera never goes NaN -> proves the render pipeline works end-to-end with a
    // valid bike (bike is frozen at the start line; not playable, just a visual/causality confirmation).
    static bool freeze = getenv("XG2_FREEZE") != nullptr;
    if (freeze) {
        static uint32_t snap[12][0x668/4]; static bool have[12] = {false};
        uint32_t phase = R(0x80181E48);
        for (int r = 0; r < rc; r++) {
            uint32_t* w = (uint32_t*)(rdram + ((0x80170880u + (uint32_t)r * 0x668u) & 0x1FFFFFFF));
            float px; __builtin_memcpy(&px, &w[0], 4);
            bool valid = (px == px) && (px > 1000.0f || px < -1000.0f);
            if (valid && phase == 2) { __builtin_memcpy(snap[r], w, sizeof(snap[r])); have[r] = true; }
            else if (have[r]) {
                // SURGICAL restore: fix words that are currently NaN or the -1 sentinel, from the
                // last-valid snapshot. Leaves live pointers (bike model ptrs unkC/unk6C) and valid
                // computed values untouched -> kills the NaN cascade without feeding RT64 a stale ptr.
                for (int i = 0; i < 0x668/4; i++) {
                    uint32_t cur = w[i];
                    bool broken = ((cur & 0x7F800000u) == 0x7F800000u && (cur & 0x7FFFFFu) != 0) || cur == 0xFFFFFFFFu;
                    if (broken) w[i] = snap[r][i];
                }
                // Also PIN the transform block (pos+bbox+up, 0x00..0x48) to the start-line snapshot: the
                // physics teleports pos to origin (0,0,0 -- not NaN, so the surgical pass misses it),
                // which loses the camera target. Pinning keeps the bike visible at the start line.
                for (int i = 0; i < 0x4C/4; i++) w[i] = snap[r][i];
                // BASISPIN: pin the forward/right/up basis to an IDENTITY unit basis (not from snap,
                // which is 0 in phase 2 per PJ64 ref -- would still NaN the chase cam). The identity
                // basis gives the chase cam valid finite unit vectors; the camera angle will be
                // generic but the view matrix stays non-degenerate.
                static const float basis[9] = {
                    1.0f, 0.0f, 0.0f,   // +0xB8: Right
                    0.0f, 1.0f, 0.0f,   // +0xC4: Up
                    0.0f, 0.0f, 1.0f }; // +0xD0: Forward
                for (int i = 0; i < 9; i++) w[0xB8/4 + i] = *(const uint32_t*)&basis[i];
            }
        }
        static long lg = 0; if (lg++ % 300 == 0) { printf("[freeze] active rc=%d phase=%u snap0=%d\n", rc, phase, (int)have[0]); fflush(stdout); }
        return;
    }
    // CORRECTED (per PJ64 reference): the real game KEEPS the -1 (0xFFFFFFFF) sentinels -- the physics
    // expects them (they're track-spline/collision "unset" markers, e.g. +2E8/+34C stay -1 forever).
    // Scrubbing -1 -> 0 was HARMFUL. Only scrub COMPUTED NaN (0x7FC..., exponent all-1s + mantissa),
    // which is the poison our physics produces where the real game stays finite. Preserve 0xFFFFFFFF.
    int total = 0;
    for (int r = 0; r < rc; r++) {
        uint32_t* w = (uint32_t*)(rdram + ((0x80170880u + (uint32_t)r * 0x668u) & 0x1FFFFFFF));

        // ---- 1:1 FIX: collision-walk sentinel init (curTri = -1) ----
        // The real N64 game's bike struct starts with curTri int16 = 0xFFFF ("no current triangle").
        // Our recomp's VirtualAlloc'd bike struct starts at 0. func_800F0600 then queries triangle 0
        // in an uninitialized mesh, producing a 0-magnitude normal that NaNs the chase cam eye.
        // Set the sentinel to -1 whenever both 4-byte words at bike+0x3B0..+0x3B7 are still zero
        // (i.e. uninitialized), so the real game's safe-fallback path runs and the chase cam converges.
        // Ref: mupen64plus reference log shows 0000FFFF FFFF0A00 at the same address post-init.
        if (w[0x3B0/4] == 0 && w[0x3B4/4] == 0) {
            w[0x3B0/4] = 0x0000FFFFu;  // curTri = -1 (N64 bytes 00 00 FF FF at +0x3B0..+0x3B3)
            w[0x3B4/4] = 0xFFFF0A00u;  // upper word: matches the real game's initial padding
            static int sentinel_warned = 0;
            if (sentinel_warned++ < 4) {
                printf("[bikeinit] racer %d: initialized curTri sentinel to -1 (1:1 with real N64 game)\n", r);
                fflush(stdout);
            }
        }

        for (int i = 0; i < 0x668/4; i++) {
            uint32_t v = w[i];
            bool nan = (v & 0x7F800000u) == 0x7F800000u && (v & 0x7FFFFFu) != 0;
            if (nan && v != 0xFFFFFFFFu) { w[i] = 0; total++; }   // computed NaN -> 0; keep -1 sentinels
        }
    }
    static long lg = 0;
    if (total && (lg++ % 200 == 0)) { printf("[bikeinit] scrubbed %d computed-NaN fields (call#%ld)\n", total, lg); fflush(stdout); }
}

// DIV-BY-ZERO FIX (PREPEND on func_800F3F74, the race frame-updater, runs once/frame).
// ROOT CAUSE (confirmed via PJ64 write-breakpoint + our runtime dump): the physics at 0x800F589C
// does `x / (float)(bike+0x650)` where bike+0x650 is a per-frame counter the game increments each
// frame (at 0x800F41A0). In our recomp that counter stays 0 forever -> 0.0/0.0 = 0x7FC00000 (NaN)
// -> poisons the bike orientation (+0xB8..+0xCC) -> bike/camera/view-matrix NaN -> black race.
// The game's own increment path (after its per-racer loop) isn't being reached; replicate it here so
// the divisor is >=1, matching the real N64. Env XG2_DIV650 gates it (default OFF for now / testing).
extern "C" void xg2_div650fix(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    static bool on = getenv("XG2_DIV650") != nullptr;
    if (!on) return;
    auto R = [&](uint32_t a)->uint32_t { return *(uint32_t*)(rdram + (a & 0x1FFFFFFF)); };
    int rc = (int)R(0x80173C28); if (rc < 1) return; if (rc > 12) rc = 12;
    for (int r = 0; r < rc; r++) {
        uint32_t addr = (0x80170880u + (uint32_t)r * 0x668u + 0x650u) & 0x1FFFFFFF;
        int32_t* c = (int32_t*)(rdram + addr);
        *c = *c + 1;                                   // increment the per-frame counter (the divisor)
    }
    static int lg = 0; if (lg++ % 120 == 0) { int32_t c0 = *(int32_t*)(rdram + ((0x80170880u+0x650u)&0x1FFFFFFF)); printf("[div650fix] bike0+0x650 now=%d\n", c0); fflush(stdout); }
}

// EXECUTION TRACE (XG2_EXECTRACE): log each key race-chain function call + args, in the same format as
// the PJ64 trace (xg2_trace.js), so the two can be diffed 1:1 to find the first divergence. Per-name
// caps (keyed by the stable string-literal pointer) so per-frame funcs don't flood.
extern "C" void xg2_exectrace(uint8_t* rdram, recomp_context* ctx, const char* name, int cap) {
    (void)rdram;
    static bool on = getenv("XG2_EXECTRACE") != nullptr;
    if (!on) return;
    static const char* names[40]; static int counts[40]; static int nn = 0;
    int i; for (i = 0; i < nn; i++) if (names[i] == name) break;
    if (i == nn) { if (nn < 40) { names[nn] = name; counts[nn] = 0; nn++; } else return; }
    if (counts[i] >= cap) return;
    counts[i]++;
    printf("[exec] [%d] %-20s a0=0x%08X a1=0x%08X a2=0x%08X a3=0x%08X\n", counts[i], name,
           (uint32_t)ctx->r4, (uint32_t)ctx->r5, (uint32_t)ctx->r6, (uint32_t)ctx->r7);
    fflush(stdout);
}

extern "C" void xg2_df880(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    static bool on = getenv("XG2_EXECTRACE") != nullptr;
    if (!on) return;
    auto R = [&](uint32_t a) { return *(uint32_t*)(rdram + (a & 0x1FFFFFFF)); };
    static int n = 0;
    if (n++ < 6) {
        printf("[df880] gate D_800E1F48=%08X curScr(1F68)=%08X 1F6C=%08X 4A9C=%08X 650C=%08X\n",
               R(0x800E1F48u), R(0x800E1F68u), R(0x800E1F6Cu), R(0x800E4A9Cu), R(0x800E650Cu));
        fflush(stdout);
    }
}

extern "C" void xg2_wheel_dump(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    static bool on = getenv("XG2_EXECTRACE") != nullptr;
    if (!on) return;
    static int n = 0;
    if (n++ < 8) {
        printf("[wheel] a0=0x%08X a1=0x%08X a2=0x%08X a3=0x%08X\n",
               (uint32_t)ctx->r4, (uint32_t)ctx->r5, (uint32_t)ctx->r6, (uint32_t)ctx->r7);
        fflush(stdout);
    }
}

// Trace the outer wheel-confirm dispatcher.  This is the call that selects the
// action branch before the deeper menu handler writes the next game mode.
extern "C" void xg2_wheel2_dump(uint8_t* rdram, recomp_context* ctx) {
    static int n = 0;
    if (n >= 48) return;
    auto ok = [](uint32_t a) { return a >= 0x80000000u && a < 0x80800000u; };
    auto rd = [&](uint32_t a) { return *(uint32_t*)(rdram + (a & 0x1FFFFFFFu)); };
    uint32_t a1 = (uint32_t)ctx->r5;
    printf("[wheel-dispatch] #%d action(a2)=%u a0=0x%08X a1=0x%08X mode=0x%X",
           n, (uint32_t)ctx->r6, (uint32_t)ctx->r4, a1, rd(0x80184580u));
    if (ok(a1)) printf(" sel=%d table=0x%08X", (int)rd(a1 + 0x14), rd(a1 + 0x0C));
    printf("\n");
    fflush(stdout);
    n++;
}

// TRACK-STRUCT WATCH: log D_80174BF8 (the loaded-level linked-list head, source of the collision
// pointer D_8017CCB8) at key points, to catch exactly when/why it goes NULL for the race.
extern "C" void xg2_trackwatch(uint8_t* rdram, recomp_context* ctx, const char* tag) {
    (void)ctx;
    static int n = 0;
    if (n >= 40) return;
    uint32_t v = *(uint32_t*)(rdram + (0x80174BF8u & 0x1FFFFFFF));
    printf("[trackwatch] %-10s D_80174BF8=0x%08X\n", tag, v);
    fflush(stdout); n++;
}

// SCENE-GRAPH DIAGNOSTIC: log the track struct + collision source + scene base
// on every phase transition and throttled in phase 0. The race scene is a
// black screen -- the user sees a single frame, then nothing. This tells us
// whether the scene pointers SURVIVE the phase 2 -> 0 transition, or whether
// they get clobbered by some downstream code (heap bump, asset fixup, etc).
//
// Hooked via PREPEND on func_8006D1EC (the per-screen 3D scene renderer), so
// the logged state reflects exactly what the renderer sees.
//
// Gated by XG2_SCENEDBG=1 (default OFF -- this is a diagnostic, not a fix).
extern "C" void xg2_scenedbg(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    bool enabled = (getenv("XG2_SCENEDBG") != nullptr);
    if (!enabled) return;

    auto rd = [&](uint32_t a){ return *(uint32_t*)(rdram + (a & 0x1FFFFFFF)); };
    auto ok = [](uint32_t a){ return a >= 0x80000000u && a < 0x80800000u; };

    uint32_t track  = rd(0x80174BF8);
    uint32_t coll   = rd(0x8017CCB8);
    uint32_t c8     = ok(coll) ? rd(coll + 8) : 0;
    uint32_t mesh   = ok(c8)   ? rd(c8 + 0x38) : 0;
    uint32_t phase  = rd(0x80181E48);
    uint32_t frame  = rd(0x80173D08);
    // D_80174730 = id5 render-queue (libultra OSMesgQueue).
    // +0x08 = validCount, +0x10 = msgCount. 0/N means empty.
    uint32_t qvalid = rd(0x80174730 + 0x08);
    uint32_t qcap   = rd(0x80174730 + 0x10);
    // 0x80173C28 = active-bike counter.
    uint32_t racers = rd(0x80173C28);

    static uint32_t last_phase = 0xFFFFFFFFu;
    static int n_calls = 0;
    bool phase_changed = (phase != last_phase);
    // Call-count throttle: every 5th call logs (camera dispatcher fires ~0.6x/s,
    // so this gives ~3 logs/s = ~90/30s = readable). Always log on phase change.
    bool periodic = ((++n_calls % 5) == 0);

    if (phase_changed || periodic) {
        printf("[scenedbg] frame=%u phase=%u track=0x%08X coll=0x%08X c8=0x%08X mesh=0x%08X | racers=%u renderQ=%u/%u",
               frame, phase, track, coll, c8, mesh, racers, qvalid, qcap);
        if (ok(c8)) {
            printf(" | scene: pool(+38)=0x%08X count(+58)=%u recbase(+50)=0x%08X nodeoff(+160)=0x%08X",
                   rd(c8+0x38), rd(c8+0x58), rd(c8+0x50), rd(c8+0x160));
        } else {
            printf(" | scene: <c8 invalid 0x%08X>", c8);
        }
        printf("\n");
        fflush(stdout);
    }

    last_phase = phase;
}



// COLLISION-QUERY DEBUG: the collision walk (func_800F1604) starts from the bike's last triangle
// (arg0->unk2) and walks the mesh to find the triangle under the query position (arg1). If it never
// finds one it returns a zero surface vector -> normalize(0) -> NaN. Log the query inputs + mesh data,
// and (via xg2_collhit on func_800F0600) whether the walk EVER succeeds. Env XG2_COLLDBG.
extern "C" void xg2_collquery(uint8_t* rdram, recomp_context* ctx) {
    static bool on = getenv("XG2_COLLDBG") != nullptr;
    static bool collfix_en = getenv("XG2_COLLFIX") != nullptr;
    if (!on && !collfix_en) return;
    auto rd = [&](uint32_t a){ return *(uint32_t*)(rdram + (a & 0x1FFFFFFF)); };
    auto rh = [&](uint32_t a){ return *(uint16_t*)(rdram + ((a & 0x1FFFFFFF) ^ 2)); };
    auto rf = [&](uint32_t a){ float f; uint32_t v = rd(a); __builtin_memcpy(&f,&v,4); return f; };
    uint32_t a0 = (uint32_t)ctx->r4, a1 = (uint32_t)ctx->r5;
    // Evidence-only camera collision capture. The camera uses a separate hidden
    // route/collision state; record what the walker actually selected.
    if (a0 == 0x80090FECu && getenv("XG2_CAMCOLLDBG")) {
        static FILE* log = nullptr;
        static unsigned ncam = 0;
        if (!log) log = fopen("C:/Users/pi/game/camcollision.log", "w");
        uint32_t cb0 = rd(0x8017CCB8), c80 = (cb0 >= 0x80000000u && cb0 < 0x80800000u) ? rd(cb0 + 8) : 0;
        uint32_t mesh0 = (c80 >= 0x80000000u && c80 < 0x80800000u) ? rd(c80 + 0x38) : 0;
        uint32_t tri0 = (uint32_t)ctx->r6;
        int arrived0 = (mesh0 && tri0 >= mesh0 && tri0 < 0x80800000u) ? (int)((tri0 - mesh0) / 0x38u) : -2;
        if (log && (ncam < 240 || (ncam % 300) == 0)) {
            auto I0 = [&](uint32_t a) -> int { return *(int32_t*)(rdram + (a & 0x1FFFFFFFu)); };
            auto F0 = [&](uint32_t a) -> float { uint32_t w = rd(a); float f; memcpy(&f, &w, sizeof(f)); return f; };
            bool qok = a1 >= 0x80000000u && a1 < 0x80800000u;
            fprintf(log, "#%u phase=%u camTri=%d triAddr=%08X tri=(%d,%d,%d) query=(%.1f,%.1f,%.1f) "
                         "eye=(%.1f,%.1f,%.1f) bike=(%.1f,%.1f,%.1f) camRail=%u/%u bikeRail=%u/%u "
                         "D8017CCB8=%08X scene=%08X mesh=%08X\n",
                    ncam, rd(0x80181E48u), arrived0, tri0,
                    arrived0 >= 0 ? I0(tri0) : 0, arrived0 >= 0 ? I0(tri0 + 4u) : 0, arrived0 >= 0 ? I0(tri0 + 8u) : 0,
                    qok ? F0(a1) : 0.0f, qok ? F0(a1 + 4u) : 0.0f, qok ? F0(a1 + 8u) : 0.0f,
                    F0(0x80090EA0u), F0(0x80090EA4u), F0(0x80090EA8u),
                    F0(0x80170880u), F0(0x80170884u), F0(0x80170888u),
                    (unsigned)rh(a0 + 0x84u), (unsigned)rh(a0 + 0x86u),
                    (unsigned)rh(0x80170C30u + 0x84u), (unsigned)rh(0x80170C30u + 0x86u),
                    cb0, c80, mesh0);
            fflush(log);
        }
        ++ncam;
    }
    // Focus on the RACER's collision state (bike[0]+0x3B0 = 0x80170C30) during racing (phase 0).
    if (a0 != 0x80170C30u) return;
    // COLLISION-STATE PRESERVE (XG2_COLLFIX, runs independently of the debug logging): the race-start
    // memset zeros the racer's collision state, losing the valid triangle indices; the walk then starts
    // from the null triangle -> NaN. The REAL game NEVER loses it (curTri stays valid). Snapshot the two
    // index words (+3B0,+3B4) while the current triangle is valid, and restore them when they get zeroed.
    {
        static bool collfix = getenv("XG2_COLLFIX") != nullptr;
        if (collfix) {
            auto rd2 = [&](uint32_t x){ return *(uint32_t*)(rdram + (x & 0x1FFFFFFF)); };
            auto rh2 = [&](uint32_t x){ return *(uint16_t*)(rdram + ((x & 0x1FFFFFFF) ^ 2)); };
            // Preserve the FULL collision-state block (curTri isn't enough; the walk also uses the last
            // contact point/normal at +8.. ). Snapshot 0x80 bytes while valid, restore when zeroed.
            const int N = 0x80/4;
            static uint32_t snap[N]; static bool have = false;
            uint16_t idx = rh2(a0 + 2);
            int16_t cur = (int16_t)rh2(a0 + (uint32_t)idx*2 + 4);
            uint32_t* st = (uint32_t*)(rdram + (a0 & 0x1FFFFFFF));
            if (cur > 0) { for (int i=0;i<N;i++) snap[i]=st[i]; have = true; }              // valid -> remember
            else if (have) { for (int i=0;i<N;i++) st[i]=snap[i]; }                         // zeroed -> restore
        }
    }
    static int n = 0; if (n >= 24) return;
    uint32_t cb = rd(0x8017CCB8), c8 = (cb>=0x80000000u&&cb<0x80800000u)?rd(cb+8):0;
    uint32_t mesh = (c8>=0x80000000u&&c8<0x80800000u)?rd(c8+0x38):0;
    uint32_t idx = rh(a0+2);
    int16_t curTri  = (int16_t)rh(a0 + idx*2 + 4);
    uint32_t tri = (curTri > 0 && mesh) ? mesh + (uint32_t)curTri*0x38 : 0;   // the current triangle's data
    auto rs = [&](uint32_t x){ return (int16_t)*(uint16_t*)(rdram + ((x & 0x1FFFFFFF) ^ 2)); };
    printf("[collq-racer] #%d phase=%d curTri=%d | bikePos=(%.1f,%.1f,%.1f) | tri%d vtx=(%.1f,%.1f,%.1f) nrm(short)=(%d,%d,%d) raw+0..14=%08X,%08X,%08X,%08X,%08X,%08X\n",
           n, (int)rd(0x80181E48), curTri,
           rf(0x80170880),rf(0x80170884),rf(0x80170888),
           curTri, tri?rf(tri+0):0, tri?rf(tri+4):0, tri?rf(tri+8):0,
           tri?rs(tri+0xC):0, tri?rs(tri+0xE):0, tri?rs(tri+0x10):0,
           tri?rd(tri+0):0, tri?rd(tri+4):0, tri?rd(tri+8):0, tri?rd(tri+0xC):0, tri?rd(tri+0x10):0, tri?rd(tri+0x14):0);
    fflush(stdout); n++;
}
// Player's arrived collision triangle (index + flag halfword @+0x16), captured every frame from the
// player's func_800F0600 call, for the off-road diagnostic to correlate with curTri=-1.
volatile int g_player_tri = -2; volatile uint32_t g_player_triflag = 0;
// Per-frame camera-probe results for the eye-driver hunt (read+reset by xg2_offroad_dbg):
volatile int g_fec_seg = -9, g_bd10_seg = -9, g_bd10_segY = 0, g_anchor_fired = 0;
extern "C" void xg2_collhit(uint8_t* rdram, recomp_context* ctx) {
    // Capture the PLAYER's arrived triangle regardless of XG2_COLLDBG (needed by XG2_OFFROAD).
    // func_800F0600(arg0=collState, arg1=queryPt, arg2=triangleAddr, ...). Player collState = 0x80170C30.
    uint32_t a0 = (uint32_t)ctx->r4;
    auto R = [&](uint32_t a){ return *(uint32_t*)(rdram + (a & 0x1FFFFFFF)); };
    auto FF = [&](uint32_t a){ float f; uint32_t w=R(a); memcpy(&f,&w,4); return f; };
    uint32_t ctxp = R(0x8017CCB8);
    uint32_t c8   = (ctxp>=0x80000000u&&ctxp<0x80800000u) ? R(ctxp+8) : 0;
    uint32_t mesh = (c8  >=0x80000000u&&c8  <0x80800000u) ? R(c8+0x38) : 0;
    uint32_t triAddr = (uint32_t)ctx->r6;
    int arrivedTri = (mesh && triAddr >= mesh && triAddr < 0x80800000u) ? (int)((triAddr - mesh)/0x38) : -2;
    // The bike's func_800F0600 runs (physics) BEFORE the camera's (render) each frame; capture the bike's
    // real 3-segment surface triangle (arg2=r6, arg3=r7, arg4 @caller_sp+0x10) so the camera anchor can
    // reuse the EXACT valid triangle (not a degenerate collapse) when it needs the bike's rail.
    static uint32_t g_bike_s2 = 0, g_bike_s3 = 0, g_bike_s4 = 0;
    static uint16_t g_bike_rail0 = 0, g_bike_rail1 = 0;     // bike's rail-id halfwords (+0x84/+0x86); valid for the whole frame after the bike's func_800F0600 runs
    if (a0 == 0x80170C30u && arrivedTri >= 0) {
        g_player_tri = arrivedTri;
        g_player_triflag = *(uint16_t*)(rdram + (((triAddr + 0x16) & 0x1FFFFFFF) ^ 2));  // +0x16 halfword
        g_bike_s2 = (uint32_t)ctx->r6; g_bike_s3 = (uint32_t)ctx->r7;
        g_bike_s4 = *(uint32_t*)(rdram + ((uint32_t)(ctx->r29 + 0x10) & 0x1FFFFFFF));
        g_bike_rail0 = *(uint16_t*)(rdram + (((a0 + 0x84u) & 0x1FFFFFFFu) ^ 2));
        g_bike_rail1 = *(uint16_t*)(rdram + (((a0 + 0x86u) & 0x1FFFFFFFu) ^ 2));
    }
    // record per-frame probe results for the eye-driver hunt
    if (arrivedTri >= 0) {
        if (a0 == 0x80090FECu) g_fec_seg = arrivedTri;
        else if (a0 == 0x8017BD10u) {
            g_bd10_seg = arrivedTri;
            g_bd10_segY = (int)*(int32_t*)(rdram + ((triAddr + 4) & 0x1FFFFFFF));
        }
    }
    // [dip-hunt] PROBE -- always-on, throttled (XG2_CAMANCHOR / XG2_HUNT NOT required).
    // In phase==0 (racing) catch the X-bridge EXIT cross-edge scenario: camera walker landed
    // on a segment FAR from the bike by INDEX (>15) but at SIMILAR height (<150u). This is
    // the geometric signature of the residual camera dip at the EXIT. Fires whether or not
    // the XG2_CAMANCHOR override also triggers, so we can correlate with [camanchor]:
    //  - wrongRail=true + eyeY << bikeY  ->  override fired but its arg rewrite didn't
    //                                       propagate (downstream re-derives from a value
    //                                       we didn't touch -- multi-frame eye-spring inertia
    //                                       or a 4th arg we missed).
    //  - wrongRail=false + eyeY << bikeY ->  rails ACTUALLY match at EXIT -- hypothesis #1
    //                                       was right (parallel-merge sharing rail-id)
    //                                       and we need a topology or Y-clamp fallback.
    // Throttled: every 10th qualifying call. Always-on (not env-gated) until the EXIT
    // dip is fully resolved; comment out later as part of release hygiene.
    {
        static std::atomic<unsigned> dh_n{0};
        if (a0 == 0x80090FECu && g_player_tri >= 0 && arrivedTri >= 0) {
            uint32_t dh_phase = *(uint32_t*)(rdram + (0x80181E48u & 0x1FFFFFFF));
            if (dh_phase == 0u) {
                int idxDelta = (int)arrivedTri - (int)g_player_tri;
                int absIdx = idxDelta < 0 ? -idxDelta : idxDelta;
                if (absIdx > 15) {
                    float camSegY  = (float)*(int32_t*)(rdram + ((triAddr + 4) & 0x1FFFFFFF));
                    float bikeSegY = (float)*(int32_t*)(rdram + ((mesh + (uint32_t)g_player_tri*0x38u + 4) & 0x1FFFFFFF));
                    float dy = camSegY - bikeSegY;
                    if (fabsf(dy) < 150.0f) {
                        uint16_t camR0 = *(uint16_t*)(rdram + (((a0 + 0x84u) & 0x1FFFFFFFu) ^ 2));
                        uint16_t camR1 = *(uint16_t*)(rdram + (((a0 + 0x86u) & 0x1FFFFFFFu) ^ 2));
                        float eyeY  = FF(0x80090EA0u + 4);
                        float bikeY = FF(0x80170880u + 4);
                        bool wrongR = (camR0 != g_bike_rail0) || (camR1 != g_bike_rail1);
                        if ((dh_n.fetch_add(1, std::memory_order_relaxed) % 10) == 0) {
                            printf("[dip-hunt] camSeg=%d bikeSeg=%d dy=%.0f camRail=%u/%u bikeRail=%u/%u eyeY=%.0f bikeY=%.0f wrongRail=%d\n",
                                   arrivedTri, (int)g_player_tri, dy,
                                   (unsigned)camR0, (unsigned)camR1,
                                   (unsigned)g_bike_rail0, (unsigned)g_bike_rail1,
                                   eyeY, bikeY, (int)wrongR);
                            fflush(stdout);
                        }
                    }
                }
            }
        }
    }
    // CAMERA-RAIL ANCHOR (XG2_CAMANCHOR): the camera's collision (a0=0x80090FEC) walks the ribbon route
    // line and at crossovers JUMPS to the wrong (far) route branch -> camera anchors to a route segment
    // ~hundreds of indices away -> dips under the track. func_800F0600 computes the camera's surface from
    // the segment triangle in arg2/arg3 (ctx->r6/r7). When the camera's arrived segment is far from the
    // BIKE's (which always resolves the correct rail), rewrite arg2/arg3 to the bike's segment so the
    // camera's surface comes from the bike's route line. (arg4 on the stack keeps a small blend weight.)
    {
        // PIVOT-A: hard-disable the surface-arg override to A/B-test root-cause diagnosis.  The override rewrites arg2/arg3 with the bike's triangle while leaving arg1 (camera query position) untouched, which causes func_800F0600's edge-pushout math to project the camera onto a far-distant plane, producing 20,000+ unit planar displacements that poison func_80097F10's spring `want`. A/B-test: if camera now tracks correctly with override OFF, this hypothesis is confirmed. Next iteration: PIVOT-B (topology) or PIVOT-C (Y-clamp at func_80097F10 exit) that don't have this side effect.
        static bool anchor = false;  // was: getenv("XG2_CAMANCHOR") != nullptr;
        static bool velzero_on = getenv("XG2_CAMANCHOR2") != nullptr;  // velocity-retard (idle-the-spring) fallback; default OFF, opt-in for bisective testing
        // Override ONLY a true cross-route jump: the camera's resolved segment is PHYSICALLY far from the
        // camera's query point (arg1). A legit overhead/ramp segment is physically close (within a segment
        // length ~few hundred units) even if far in route-INDEX; the X-bridge jump is ~9800 units away.
        // Index distance is the wrong test -- it forced the camera down onto the bike's segment on ramps.
        // Phase gate: only run the override (and velocity-zero) during RACING (phase 0). Attract-mode
        // cinematics (phase 2 fly-around, phase 3+ demos) deliberately put the camera where dist/height/rail
        // disagree with the bike; without this gate, the override would mis-trigger and corrupt the cinematic.
        if (anchor && a0 == 0x80090FECu && g_player_tri >= 0 && arrivedTri >= 0 && R(0x80181E48) == 0u) {
            uint32_t a1 = (uint32_t)ctx->r5;   // camera query point (float x/y/z)
            auto Wv = [&](uint32_t a){ return (float)*(int32_t*)(rdram + (a & 0x1FFFFFFF)); };  // int vertex -> float
            if (a1 >= 0x80000000u && a1 < 0x80800000u) {
                float dx = FF(a1)   - Wv(triAddr);
                float dy = FF(a1+4) - Wv(triAddr+4);
                float dz = FF(a1+8) - Wv(triAddr+8);
                float dist = sqrtf(dx*dx + dy*dy + dz*dz);
                // Three failure modes, three tests:
                //  (1) CROSSOVER: camera resolves to a physically FAR segment (>2500u from its query pt).
                //  (2) CROSS-EDGE at the X-bridge EXIT: camera flickers to the ribbon's OTHER edge -- close
                //      in distance but at a different HEIGHT than the bike's segment. On flattish ground
                //      (bike up.y>0.85) the camera surface must be near the bike's; a big Y gap = wrong edge.
                //      (Loops/ramps have up.y<0.85 and legitimately differ in height -> excluded.)
                //  (3) RAIL-ID MISMATCH (NEW): camera's collision-state rail-id halfwords (+0x84/+0x86)
                //      disagree with the bike's read this frame. Cleaner than (2) for the SAME-height
                //      cross-edge case -- e.g. X-bridge EXIT where Y-gap <150 but rails diverge.
                float camSegY  = Wv(triAddr + 4);
                float bikeSegY = Wv(mesh + (uint32_t)g_player_tri*0x38u + 4);
                float upy = FF(0x80170880u + 0x44);
                bool wrongEdge = (upy > 0.85f) && (fabsf(camSegY - bikeSegY) > 150.0f);
                uint16_t camRail0 = *(uint16_t*)(rdram + (((a0 + 0x84u) & 0x1FFFFFFFu) ^ 2));
                uint16_t camRail1 = *(uint16_t*)(rdram + (((a0 + 0x86u) & 0x1FFFFFFFu) ^ 2));
                bool wrongRail = (camRail0 != g_bike_rail0) || (camRail1 != g_bike_rail1);
                if ((dist > 2500.0f || wrongEdge || wrongRail) && g_bike_s2 && g_bike_s3 && g_bike_s4) {
                    // Use the bike's REAL 3-segment triangle (captured this frame) so the camera surface
                    // is a valid, correct plane on the bike's rail -- NOT a degenerate collapse (which
                    // NaN'd -> black screen) and NOT a partial blend toward the far rail (residual dip).
                    ctx->r6 = (gpr)(int32_t)g_bike_s2;   // arg2
                    ctx->r7 = (gpr)(int32_t)g_bike_s3;   // arg3
                    *(uint32_t*)(rdram + ((uint32_t)(ctx->r29 + 0x10) & 0x1FFFFFFF)) = g_bike_s4;  // arg4
                    g_anchor_fired = 1;
                    // Multi-frame inertia fallback (XG2_CAMANCHOR2=1): zero the chase camera
                    // velocity scalar so the spring integrator in func_80097F10 -- vel += (want-eye)*0.043;
                    // eye += vel; vel *= 0.8 (per xg2_force_racer cam_good[] at lines ~1112-1129) --
                    // cannot carry the dip forward across frames. The spring wrote a velocity toward
                    // the previously-wrong surface for several frames; without this, the dip is
                    // visible for 3-5 frames even after our surface-triangle rewrite. Defaults OFF
                    // (XG2_CAMANCHOR2 must be set) so the two fixes can be bisected independently.
                    if (velzero_on) {
                        static const uint32_t VEL_OFF[3] = { 0x80090EA0u + 0x24u, 0x80090EA0u + 0x28u, 0x80090EA0u + 0x2Cu };
                        // One-shot [vel-verify] probe: print the bytes at these offsets BEFORE we zero them.
                        // If they read as plausible velocity (modest finite float values, not NaN/sentinel), the
                        // offset assumption holds; if they read as garbage or another struct field we misdiagnosed,
                        // the print surfaces that FAITHFULLY (no silent field corruption). Remove this once verified.
                        static int velverify_n = 0;
                        if (velverify_n++ == 0) {
                            static const char* VEL_NAME[3] = { "vel.x+0x24", "vel.y+0x28", "vel.z+0x2C" };
                            for (int vi = 0; vi < 3; vi++) {
                                uint32_t cur = *(uint32_t*)(rdram + (VEL_OFF[vi] & 0x1FFFFFFFu));
                                printf("[vel-verify] cam.%s = 0x%08X (float %g)%s\n", VEL_NAME[vi], cur, (double)*(float*)&cur,
                                       (cur & 0x7F800000u) == 0x7F800000u ? "  <<< (NaN, suspect)" : "");
                            }
                            fflush(stdout);
                        }
                        // Axis mask (bisective knob). Default XYZ. Set XG2_CAMANCHOR2_YONLY=1 to zero only Y,
                        // so we can isolate "is the dip purely vertical, or does horizontal jitter also persist?".
                        static int vel_axis_mask = -1;
                        if (vel_axis_mask < 0) vel_axis_mask = getenv("XG2_CAMANCHOR2_YONLY") ? 1 /*Y only*/ : 7 /*XYZ*/;
                        for (int vi = 0; vi < 3; vi++) {
                            // 50%-cut decay (vel *= 0.5) instead of full zero. Reasoning: full zero destroyed
                            // the eye-spring's momentum, leaving no inertia to catch up to a moving bike on
                            // sustained cross-edges; eye permanently lagged behind the bike. 50% retention
                            // preserves enough momentum to converge within a few frames. If dip reappears,
                            // tighten the factor (0.1) or pivot to (b) Y-clamp at func_80097F10 exit.
                            if ((vel_axis_mask >> vi) & 1) {
                                float vch = *(float*)(rdram + (VEL_OFF[vi] & 0x1FFFFFFFu));
                                *(float*)(rdram + (VEL_OFF[vi] & 0x1FFFFFFFu)) = vch * 0.5f;
                            }
                        }
                        // Throttled counter: every 60th override fire, print how many writes we did in the last batch.
                        static int vn = 0; if ((++vn % 60) == 0) { printf("[vel-zero] %d writes since last batch (axis_mask=0x%X phase==0)\n", 60, vel_axis_mask); fflush(stdout); }
                    }
                    static int an = 0; if (an++ < 8) {
                        const char* why = wrongRail ? (dist > 2500.0f ? "rail+far" : (wrongEdge ? "rail+edge" : "rail"))
                                          : (dist > 2500.0f ? "dist" : "edge");
                        printf("[camanchor] %s camSeg=%d dist=%.0f camRail=%u/%u bikeRail=%u/%u vel0=%d -> use bike tri @%08X/%08X/%08X\n",
                               why, arrivedTri, dist, (unsigned)camRail0, (unsigned)camRail1,
                               (unsigned)g_bike_rail0, (unsigned)g_bike_rail1,
                               velzero_on ? 1 : 0,
                               g_bike_s2, g_bike_s3, g_bike_s4); fflush(stdout);
                    }
                }
            }
        }
    }
    // CAMERA-QUERY CAPTURE (XG2_OFFROAD): log EVERY collision query's collision-state (a0), arrived
    // triangle, and query point (arg1) while racing, to a dedicated file. At a parallel-rail seam the
    // camera's queries (a0 != 0x80170C30) land on a DIFFERENT triangle/rail than the bike's -> that's
    // the wrong-rail pick. The query point tells us where each query physically is.
    {
        static bool camq = getenv("XG2_OFFROAD") != nullptr;
        if (camq && R(0x80181E48) == 0 && arrivedTri >= 0) {   // racing only
            // FIND THE EYE DRIVER: log EVERY non-racer collision query (the camera's 7) with its arrived
            // segment's height (vertex Y) and the CURRENT camera eye Y (0x80090EA4). Whichever query's
            // surface height tracks the eye's dip at the shortcut is the one that drives the eye.
            // Racer collision states are 0x80170C30 + N*0x668 (N=0..7); exclude them.
            static FILE* c2 = fopen("C:/Users/pi/game/camdriver.log", "w");
            bool isRacer = (a0 >= 0x80170C30u && a0 <= 0x80173908u && ((a0 - 0x80170C30u) % 0x668u) == 0);
            if (c2 && !isRacer && g_player_tri >= 0 && abs(arrivedTri - g_player_tri) > 20) {
                fprintf(c2, "a0=0x%08X camSeg=%-4d segY=%d bikeSeg=%-4d eyeY=%.0f bikeY=%.0f\n",
                        a0, arrivedTri, (int)*(int32_t*)(rdram + ((triAddr+4) & 0x1FFFFFFF)),
                        (int)g_player_tri, FF(0x80090EA4), FF(0x80170884));
                fflush(c2);
            }
            static FILE* cf = fopen("C:/Users/pi/game/camquery.log", "w");
            // Log a camera query (a0 != bike) only when it resolves to a DIFFERENT rail than the bike's
            // last triangle (|delta|>15 = a seam divergence). Include the bike ref so we see both rails.
            if (cf && a0 == 0x80090FECu && g_player_tri >= 0 && abs(arrivedTri - g_player_tri) > 15) {
                // Dump the GEOMETRY of the camera's arrived triangle (int vertices @+0/4/8, +0xC..+0x14)
                // AND the bike's, to see if the camera's is DEGENERATE ("shooting out of nowhere") — the
                // user's PC-decomp memory of bad collision lines at these same spots.
                auto W = [&](uint32_t a){ return (int)*(int32_t*)(rdram + (a & 0x1FFFFFFF)); };
                uint32_t camTriA = triAddr;                          // camera's arrived triangle addr
                uint32_t bikeTriA = mesh + (uint32_t)g_player_tri * 0x38;
                uint32_t a1 = (uint32_t)ctx->r5; bool a1ok = a1 >= 0x80000000u && a1 < 0x80800000u;
                fprintf(cf, "CAM camTri=%-4d v=(%d,%d,%d) nrm@C..14=%08X,%08X,%08X | bikeTri=%-4d v=(%d,%d,%d) | camPt=(%.0f,%.0f,%.0f)\n",
                        arrivedTri, W(camTriA),W(camTriA+4),W(camTriA+8),
                        (uint32_t)W(camTriA+0xC),(uint32_t)W(camTriA+0x10),(uint32_t)W(camTriA+0x14),
                        (int)g_player_tri, W(bikeTriA),W(bikeTriA+4),W(bikeTriA+8),
                        a1ok?FF(a1):0.0f, a1ok?FF(a1+4):0.0f, a1ok?FF(a1+8):0.0f);
                fflush(cf);
            }
        }
    }
    static bool on = getenv("XG2_COLLDBG") != nullptr;
    if (!on) return;
    static int n = 0; if (n < 10) { printf("[collhit] func_800F0600 reached (a0=0x%08X) -> walk FOUND a triangle\n", (uint32_t)ctx->r4); fflush(stdout); n++; }
}

// WALK-HOP TRACER: logs the sequence of triangles the collision walk visits for the RACER's query,
// so we can diff the walk path 1:1 against the real game on the same track and find the divergent hop.
// g_racer_walk is set true while inside the racer's func_800F1604; func_800F02A4 (adjacency, called per
// hop) logs the triangle index it's asked about.
static bool g_racer_walk = false;
static int g_qn = 0, g_hops = 0;
// PER-WALK hop budget: reset at every func_800F1604 entry, incremented in xg2_f02a4_guard. A legit walk
// converges in ~2-10 hops; a runaway (camera at the X-bridge crossover) loops until it hits this cap.
// The old cap was PER-FRAME=120000 -> a single runaway walk could burn ~120k hops and stall the render
// frame long enough to miss a scheduler message -> permanent X-bridge deadlock. A tight PER-WALK cap
// keeps every frame fast. thread_local so the physics-thread and render-thread walks don't share it.
thread_local long g_walk_hops = 0;
extern "C" void xg2_walkgate(uint8_t* rdram, recomp_context* ctx) {   // PREPEND on func_800F1604
    g_walk_hops = 0;                                                  // ALWAYS: new walk starts fresh
    static bool on = getenv("XG2_COLLDBG") != nullptr; if (!on) return;
    g_racer_walk = ((uint32_t)ctx->r4 == 0x80170C30u);
    if (!g_racer_walk) return;
    if (g_qn >= 20) { g_racer_walk = false; return; }   // first 20 racer queries only (mirror PJ64 QCAP)
    g_qn++; g_hops = 0;
    auto F = [&](uint32_t p){ uint32_t w=*(uint32_t*)(rdram+(p&0x1FFFFFFF)); float f; __builtin_memcpy(&f,&w,4); return f; };
    uint32_t a1=(uint32_t)ctx->r5, a2=(uint32_t)ctx->r6, a3=(uint32_t)ctx->r7;
    float a3f; __builtin_memcpy(&a3f,&a3,4);
    printf("[Q%d] func_800F1604 a1=0x%08X pt=(%.1f,%.1f,%.1f) | a2=0x%08X vec=(%.1f,%.1f,%.1f) | a3=0x%08X (%.2f)\n",
        g_qn, a1, F(a1),F(a1+4),F(a1+8), a2, F(a2),F(a2+4),F(a2+8), a3, a3f);
    // One-shot: dump the mesh ADJACENCY table (per-tri neighbor at +0x18, boundary flag at +0x50, and the
    // int vertex at +0/4/8) so we can see if adjacency is real geometry or a broken/sequential placeholder.
    if (g_qn == 2) {
        uint32_t ctxp = *(uint32_t*)(rdram + (0x8017CCB8u & 0x1FFFFFFF));
        uint32_t p2   = ctxp ? *(uint32_t*)(rdram + ((ctxp+8) & 0x1FFFFFFF)) : 0;
        uint32_t mesh = p2   ? *(uint32_t*)(rdram + ((p2+0x38) & 0x1FFFFFFF)) : 0;
        printf("[mesh] base=0x%08X  (tri: vtx@+0/4/8 int, nbr@+0x18, flag@+0x50)\n", mesh);
        auto H = [&](uint32_t p){ return (int)(int16_t)*(uint16_t*)(rdram+((p&0x1FFFFFFF)^2)); };
        auto W = [&](uint32_t p){ return (int)*(int32_t*)(rdram+(p&0x1FFFFFFF)); };
        for (int t=0; t<24; t++) {
            uint32_t r = mesh + (uint32_t)t*0x38;
            printf("[mesh] tri%-3d vtx=(%d,%d,%d) nbr(+18)=%d flag(+50)=0x%04X f16=0x%04X\n",
                t, W(r+0),W(r+4),W(r+8), H(r+0x18), (uint16_t)H(r+0x50)&0xFFFF, (uint16_t)H(r+0x16)&0xFFFF);
        }
    }
    fflush(stdout);
}
extern "C" void xg2_walkhop(uint8_t* rdram, recomp_context* ctx) {    // PREPEND on func_800F02A4
    (void)rdram;
    static bool on = getenv("XG2_COLLDBG") != nullptr; if (!on) return;
    if (!g_racer_walk) return;
    if (g_hops >= 90) return;
    g_hops++;
    printf("[Q%d]   hop %d tri=%d\n", g_qn, g_hops, (int)(int16_t)(uint16_t)ctx->r5); fflush(stdout);
}

// SIDE-TEST REPLICATION (PREPEND on func_800F035C). Recomputes the exact two-edge side test the game does
// and logs its two dot products + result for each triangle the racer walk visits, so we can SEE whether
// "arrived" (result==0) is ever reachable for our racing point, or the walk is doomed to march forever.
// func_800F035C(a0=point, a1=tri, a2=nbrA, a3=nbrB). Returns -1 (d1<0), +1 (d2>0), else 0.
extern "C" void xg2_sidetest(uint8_t* rdram, recomp_context* ctx) {
    static bool on = getenv("XG2_COLLDBG") != nullptr; if (!on) return;
    if (!g_racer_walk) return;
    static int n = 0; if (n >= 26) return;
    auto W = [&](uint32_t p){ return (double)*(int32_t*)(rdram + (p & 0x1FFFFFFF)); };
    auto F = [&](uint32_t p){ uint32_t w=*(uint32_t*)(rdram+(p&0x1FFFFFFF)); float f; __builtin_memcpy(&f,&w,4); return (double)f; };
    auto H = [&](uint32_t p){ return (double)(int16_t)*(uint16_t*)(rdram+((p&0x1FFFFFFF)^2)); };
    struct V { double x,y,z; };
    auto cross = [](V a, V b){ return V{ a.y*b.z-a.z*b.y, a.z*b.x-a.x*b.z, a.x*b.y-a.y*b.x }; };
    auto dot   = [](V a, V b){ return a.x*b.x + a.y*b.y + a.z*b.z; };
    // ground truth: the scale constant the REAL code multiplies the normal by (0 or NaN here = root cause:
    // degenerate cross -> epsilon perp -> d2>0 forever -> the walk marches forever)
    static bool once = false;
    if (!once) { once = true;
        printf("[side] T_FLT_800E6F98(scale)=%g  T_FLT_8004BDAC(eps)=%g\n", (double)(float)F(0x800E6F98), (double)(float)F(0x8004BDAC));
        // dump the constant's neighborhood to compare against PJ64 (shifted data = offset bug, noise = decode bug)
        for (uint32_t a = 0x800E6F80; a < 0x800E6FD0; a += 16) {
            printf("[side] %08X: %08X %08X %08X %08X\n", a,
                *(uint32_t*)(rdram+((a+0)&0x1FFFFFFF)), *(uint32_t*)(rdram+((a+4)&0x1FFFFFFF)),
                *(uint32_t*)(rdram+((a+8)&0x1FFFFFFF)), *(uint32_t*)(rdram+((a+12)&0x1FFFFFFF)));
        }
    }
    uint32_t pt=(uint32_t)ctx->r4, tri=(uint32_t)ctx->r5, nA=(uint32_t)ctx->r6, nB=(uint32_t)ctx->r7;
    V P{ F(pt),F(pt+4),F(pt+8) };
    V vt{ W(tri),W(tri+4),W(tri+8) }, va{ W(nA),W(nA+4),W(nA+8) }, vb{ W(nB),W(nB+4),W(nB+8) };
    V n1{ H(tri+0xC),H(tri+0xE),H(tri+0x10) };
    V e1{ va.x-vt.x, va.y-vt.y, va.z-vt.z };
    V perp1 = cross(cross(n1,e1), n1);
    double d1 = dot(V{P.x-vt.x,P.y-vt.y,P.z-vt.z}, perp1);
    V n2{ H(nA+0xC),H(nA+0xE),H(nA+0x10) };
    V e2{ vb.x-va.x, vb.y-va.y, vb.z-va.z };
    V perp2 = cross(cross(n2,e2), n2);
    double d2 = dot(V{P.x-va.x,P.y-va.y,P.z-va.z}, perp2);
    int res = (d1 < 0) ? -1 : ((d2 > 0) ? 1 : 0);
    n++;
    printf("[side] tri=%d nA=%d nB=%d | d1=%.0f d2=%.0f -> %d | P=(%.0f,%.0f,%.0f) vt=(%.0f,%.0f,%.0f) n1=(%.0f,%.0f,%.0f)\n",
        (int)(int16_t)(uint16_t)tri, (int)(int16_t)(uint16_t)nA, (int)(int16_t)(uint16_t)nB,
        d1, d2, res, P.x,P.y,P.z, vt.x,vt.y,vt.z, n1.x,n1.y,n1.z);
    fflush(stdout);
}

extern "C" void xg2_nancheck(uint8_t* rdram, recomp_context* ctx, const char* tag) {
    (void)ctx;
    static bool on = getenv("XG2_NANCK") != nullptr;
    if (!on) return;
    static long printed = 0;
    if (printed > 400) return;
    uint32_t* w = (uint32_t*)(rdram + (0x80170880u & 0x1FFFFFFF));
    auto isn = [](uint32_t x){ return (x & 0x7F800000u) == 0x7F800000u && (x & 0x7FFFFFu) != 0; };
    float px; __builtin_memcpy(&px, &w[0], 4);
    bool active = isn(w[0]) || (px > 1000.0f || px < -1000.0f);
    if (!active) return;
    // FIRST-NaN LOCALIZER: scan the whole bike struct for the LOWEST-offset NaN word (excluding the
    // legit -1 sentinels, which the real game also has). Log the tag (= physics sub-func at whose
    // entry it's seen) the FIRST time a given lowest-offset appears -> brackets the poisoning function.
    // Exclude the game's legit sentinel bit-patterns (confirmed present in the REAL game via PJ64):
    // 0xFFFFFFFF (-1) and 0xFFFF0000 (a packed/fixed sentinel at +0x2EC etc). Only TRUE computed NaN.
    auto sentinel = [](uint32_t x){ return x == 0xFFFFFFFFu || x == 0xFFFF0000u; };
    static int lastFirst = -2;
    int first = -1;
    for (int i = 0; i < 0x668/4; i++) {
        if (isn(w[i]) && !sentinel(w[i])) { first = i*4; break; }
    }
    if (first != lastFirst) {
        lastFirst = first;
        if (first < 0) printf("[nanck] %-8s firstNaN=none (clean)\n", tag);
        else printf("[nanck] %-8s firstNaN=+0x%X =0x%08X  (dir +F4/F8/FC=%08X,%08X,%08X spd110=%08X)\n",
                    tag, first, w[first/4], w[0xF4/4], w[0xF8/4], w[0xFC/4], w[0x110/4]);
        fflush(stdout); printed++;
    }
}

// CAMERA-FIX (PREPEND on func_80097F10, the camera transform/dispatcher that builds the view matrix).
// The chase camera (global 0x80090EA0) integrates a spring from its own prior eye/vel; once those went
// NaN they stay NaN (NaN+x=NaN) and the view matrix degenerates -> 3D world black. Forcing at RENDER
// time was too late (the camera update runs in the update thread first). Here, right before the matrix
// is (re)built, scrub the camera's NaN eye/target/up/vel to a valid parked chase pose so the spring has
// finite inputs and produces a finite view matrix. Default ON (band-aid); XG2_NOFORCE disables.
extern "C" void xg2_camfix(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    // (DEFAULT FLIPPED 2026-07-07) NaN-scrub band-aid from the broken-physics era; with physics healthy
    // it fights the live chase camera. Opt-in via XG2_FORCE=1 for debugging only.
    static bool doforce = getenv("XG2_FORCE") != nullptr;
    if (!doforce) return;
    if (getenv("XG2_FLYCAM") != nullptr) return;    // XG2_FLYCAM: host fly-cam writes this struct
    uint32_t camp = 0x80090EA0u;                    // the global chase camera
    float* cf = (float*)(rdram + (camp & 0x1FFFFFFF));
    uint32_t* c = (uint32_t*)cf;
    auto isn = [](uint32_t w){ return (w & 0x7F800000u) == 0x7F800000u && (w & 0x007FFFFFu) != 0; };
    // EXPERIMENT (env XG2_CAMMODE=<n>): force the camera MODE (cam+0x1DC). Tests whether a scripted/
    // animation mode (e.g. 7 = the start-of-race moving camera) renders independent of the NaN bike.
    static bool hasmode = getenv("XG2_CAMMODE") != nullptr;
    if (hasmode) {
        static uint32_t m = (uint32_t)strtol(getenv("XG2_CAMMODE"), nullptr, 0);
        c[0x1DC/4] = m;
        static int mn = 0; if (mn++ < 2) { printf("[cammode-force] forced camera mode(+1DC)=%u\n", m); fflush(stdout); }
    }
    // DYNAMIC chase fallback pose anchored to the LIVE bike position (0x80170880). The old static capture
    // (6659,885,6241) was BELOW the bike (y=1184) -> looking into the harbour underside = dark. Instead put
    // the eye ABOVE + pulled out using the fly-around offset that PROVENLY renders (fly-around eye was bike
    // +(901,157,845) and it drew the track). Target = the bike. Env XG2_CAMEYE=<dy> overrides eye height.
    uint32_t* w = (uint32_t*)(rdram + (0x80170880u & 0x1FFFFFFF));   // racer[0] (bike) transform
    float B0, B1, B2;
    __builtin_memcpy(&B0, &w[0], 4); __builtin_memcpy(&B1, &w[1], 4); __builtin_memcpy(&B2, &w[2], 4);
    bool bikevalid = (B0 == B0 && B1 == B1 && B2 == B2) && (B0 > 1000.0f || B0 < -1000.0f);
    static float dy = getenv("XG2_CAMEYE") ? (float)atof(getenv("XG2_CAMEYE")) : 300.0f;
    float good[12];
    if (bikevalid) {
        good[0]=B0+901.0f; good[1]=B1+dy;    good[2]=B2+845.0f;   // eye: above + out (fly-around-like)
        good[3]=B0;        good[4]=B1+40.0f; good[5]=B2;          // target: the bike
        good[6]=0; good[7]=1; good[8]=0;                          // up
        good[9]=good[10]=good[11]=0;                             // vel
    } else {
        static const float fb[12] = { 6659.0f,885.4f,6241.0f, 6893.8f,1254.1f,6458.5f, 0.17f,1.95f,0.16f, 0,0,0 };
        for (int i=0;i<12;i++) good[i]=fb[i];
    }
    bool bad = false;
    for (int i = 0; i < 9; i++) if (isn(c[i])) bad = true;
    if (bad) for (int i = 0; i < 12; i++) cf[i] = good[i];
    // DIAGNOSTIC: dump the camera struct fields the first few in-race frames so we can tell which words
    // are the (NaN) view matrix vs pointers -> find a scrub region that renders WITHOUT the wild-ptr crash.
    static int d = 0;
    if (getenv("XG2_CAMDUMP") && d < 3) {
        d++;
        printf("[camdump] cam=%08X:", camp);
        for (int i = 0; i < 0x64; i++) {
            uint32_t w = c[i];
            if (isn(w)) printf(" [%X]=NaN", i);
            else if (w >= 0x80000000u && w < 0x80800000u) printf(" [%X]=ptr%08X", i, w);
        }
        printf("\n"); fflush(stdout);
    }
    static int n = 0; if (n++ < 3) { printf("[camfix] reset eye/tgt/up (bad=%d)\n", (int)bad); fflush(stdout); }

}

// CAMERA-RAIL ANCHOR (XG2_CAMANCHOR=1). PREPEND on func_80097F10, runs BEFORE the camera dispatcher's
// own 7 collision queries. The camera's persistent collision state is 0x80090FEC (= camera 0x80090EA0
// + 0x14C). At parallel-rail seams (X-bridge, shortcut) the camera's collision walk drifts onto the
// LOWER crossing section (far triangle index, e.g. 680/947 vs the bike's 410) and, because the state
// persists frame-to-frame, stays there -> camera under the track. The bike's collision state
// (0x80170C30) always resolves the CORRECT rail. So seed the camera's start-triangle fields from the
// bike's each frame: the camera walk then starts on the bike's rail and stays on the upper section.
// Only the small index/curTri region (+0..+0x0C) is copied -- the surface-result fields (+0x78..) are
// left alone so the camera still computes its own surface from the correct rail.
// THE GAME'S OWN RECOVERY, force-triggered. Disassembly @0x80098E58-0x80098F50 (in func_80097F10,
// right after the camera's eye-ground query): the original game compares the camera collision state's
// rail id (+0x84+idx*2) with the bike's and, on a true mismatch, COPIES THE BIKE'S WHOLE COLLISION
// STATE BLOCK (bike+0x3B0..+0x437, 0x88 bytes) INTO THE CAMERA'S (cam+0x14C) — the built-in
// "camera on wrong rail" recovery. On our port the detection never fires (the +0x84 rail-id fields
// don't diverge the way it expects), so at parallel-rail seams the camera keeps the wrong rail.
// Here we run the SAME copy the game would, but triggered by ground truth: the camera's resolved
// segment being physically far (>2500u) from the bike's.
// (Superseded) The full-state-copy recovery clobbered adjacent camera fields (the other 6 collision
// states / params between 0x80090FEC and +0x88) -> "random collisions". The working fix is the
// surface-arg override in xg2_collhit (gated by XG2_CAMANCHOR). Kept as a no-op stub.
extern "C" void xg2_camanchor(uint8_t* rdram, recomp_context* ctx) { (void)rdram; (void)ctx; }

// SURFACE-NORMAL NaN GUARD (defense-in-depth for the 0/0 NaN cascade in func_800F0600).
// PREPEND on func_80097F10 (camera dispatcher). Runs BEFORE the camera reads the bike data.
// If bike+0x298/0x29C/0x2A0 has any NaN component (from the 0/0 divide guard not catching
// the source, or from other physics NaN sources), restore (0, 1, 0) -- the up vector. This
// breaks the NaN cascade before the chase cam reads the surface normal. The 0/0 divide
// guard in boot_code.c stops the source; this is the safety net.
// Always-on (no env gate) so it works under XG2_NOFORCE=1 (which disables xg2_camfix).
// Other NaN-prone regions (+0x2A4..+0x2C8 surface buffer, +0x130..+0x170 pos/vel) are handled
// by xg2_bikeinit (XG2_BIKEINIT=1, frame-start scrub) and xg2_force_racer (basis identity).
// OFF-ROAD / CAMERA-FLIP DIAGNOSTIC (XG2_OFFROAD=1). The bike drives fine, then at specific track
// spots the CAMERA dips under the road and an off-road reset fires. Hypothesis: the collision surface
// normal (bike up-vector) inverts at those triangles -> camera positions below the track AND the same
// bad surface reads as off-track. Keep a ring buffer of the last N frames of {pos, up, surfVec, curTri,
// cam eye/target}; when up.y drops below 0.5 (bike tilting >60 deg = flip onset) or curTri goes -1,
// dump the ring so we see the frames LEADING INTO the event (which triangle/normal triggered it).
extern "C" void xg2_offroad_dbg(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    static bool on = getenv("XG2_OFFROAD") != nullptr; if (!on) return;
    auto R = [&](uint32_t a){ return *(uint32_t*)(rdram + (a & 0x1FFFFFFF)); };
    auto F = [&](uint32_t a){ float f; uint32_t w = R(a); memcpy(&f,&w,4); return f; };
    const uint32_t bike = 0x80170880u, cam = 0x80090EA0u;
    if (R(0x80181E48) != 0) return;                          // race phase only
    auto H = [&](uint32_t a){ return *(uint16_t*)(rdram + (((a & 0x1FFFFFFF) ^ 2))); };  // byteswapped halfword
    uint16_t idx = H(bike + 0x3B2);
    int16_t curTri = (int16_t)H(bike + 0x3B0 + (uint32_t)idx * 2 + 4);
    // ONE-SHOT: dump the ROUTE-SEGMENT records (vertex @+0/4/8, normal shorts @+0xC/E/10, flag @+0x16,
    // NEXT-link @+0x18) around the X-bridge crossover (bike segments ~440-460 and the start straight
    // ~0-20 the camera jumps to). To diff our port's connectivity vs the real N64's (user's "reading the
    // lines wrong" — a crossed +0x18 link would send the walk across rails). mesh = D_8017CCB8->+8->+0x38.
    {
        static bool dumped = false;
        if (!dumped) {
            uint32_t ctxp = R(0x8017CCB8);
            uint32_t c8   = (ctxp>=0x80000000u&&ctxp<0x80800000u)?R(ctxp+8):0;
            uint32_t mesh = (c8>=0x80000000u&&c8<0x80800000u)?R(c8+0x38):0;
            if (mesh) {
                dumped = true;
                FILE* sf = fopen("C:/Users/pi/game/segrecords.log", "w");
                if (sf) {
                    auto Wi = [&](uint32_t a){ return (int)*(int32_t*)(rdram + (a & 0x1FFFFFFF)); };
                    fprintf(sf, "mesh base=0x%08X (seg stride 0x38: vtx int@+0/4/8, nrm s16@+C/E/10, flag@+16, NEXT@+18)\n", mesh);
                    auto dumpRange = [&](int lo, int hi){
                        for (int s=lo; s<=hi; s++){
                            uint32_t r = mesh + (uint32_t)s*0x38;
                            fprintf(sf, "seg%-4d vtx=(%d,%d,%d) nrm=(%d,%d,%d) flag=0x%04X NEXT(+18)=%d",
                                s, Wi(r),Wi(r+4),Wi(r+8), (int)(int16_t)H(r+0xC),(int)(int16_t)H(r+0xE),(int)(int16_t)H(r+0x10),
                                H(r+0x16), (int)(int16_t)H(r+0x18));
                            fprintf(sf, " raw:");
                            for (int o=0;o<0x38;o+=4) fprintf(sf, "%08X ", R(r+o));
                            fprintf(sf, "\n");
                        }
                    };
                    dumpRange(0, 20); fprintf(sf, "---\n"); dumpRange(440, 462); fprintf(sf, "---\n"); dumpRange(940, 1010);
                    fclose(sf);
                }
            }
        }
    }
    // Continuous per-frame log to a DEDICATED file (no interleave with the other threads' stdout).
    static FILE* fp = fopen("C:/Users/pi/game/offroad.log", "w");
    if (!fp) return;
    static int framen = 0; static float ppx=0, ppy=0, ppz=0; static bool have=false;
    framen++;
    float px=F(bike), py=F(bike+4), pz=F(bike+8);
    float uy=F(bike+0x44);
    // reset signature: a single-frame position jump (teleport back to track), curTri lost, or up flipped
    float jump = have ? sqrtf((px-ppx)*(px-ppx)+(py-ppy)*(py-ppy)+(pz-ppz)*(pz-ppz)) : 0.0f;
    const char* mark = "";
    if (jump > 150.0f) mark = "  <<< TELEPORT (reset?)";
    else if (curTri < 0) mark = "  <<< curTri=-1 (off-track flag)";
    else if (uy < 0.0f) mark = "  <<< up-vector INVERTED";
    // The game's own rail-mismatch detection (@0x80098E58) compares collstate rail-ids at +0x84+idx*2.
    // Log the full comparison inputs for BOTH states (cam 0x80090FEC, bike 0x80170C30): idx, curTri pair
    // (+4/+6), rail-id pair (+0x84/+0x86) — to see why the real recovery never fires on our port.
    auto SH = [&](uint32_t a){ return (int)(int16_t)H(a); };
    const uint32_t bcs = 0x80170C30u, ccs = 0x80090FECu;
    fprintf(fp, "f%-6d pos=(%.0f,%.0f,%.0f) up=(%.2f,%.2f,%.2f) surf=(%.2f,%.2f,%.2f) camEye=(%.0f,%.0f,%.0f) curTri=%d walkTri=%d flag=0x%04X jump=%.0f fec=%d bd10=%d bd10Y=%d anch=%d "
                "bikeCS[i=%d t=%d/%d r=%d/%d] camCS[i=%d t=%d/%d r=%d/%d]%s\n",
            framen, px,py,pz, F(bike+0x40),uy,F(bike+0x48),
            F(bike+0x298),F(bike+0x29C),F(bike+0x2A0), F(cam),F(cam+4),F(cam+8),
            curTri, g_player_tri, g_player_triflag, jump,
            g_fec_seg, g_bd10_seg, g_bd10_segY, g_anchor_fired,
            SH(bcs+2), SH(bcs+4), SH(bcs+6), SH(bcs+0x84), SH(bcs+0x86),
            SH(ccs+2), SH(ccs+4), SH(ccs+6), SH(ccs+0x84), SH(ccs+0x86), mark);
    g_anchor_fired = 0;
    // Flush only every 120 frames (~4s): a per-frame fflush stalls the render/logic thread at the
    // heavy-collision X-bridge and triggers the cooperative-scheduler deadlock. Batching avoids it.
    if ((framen % 120) == 0) fflush(fp);
    ppx=px; ppy=py; ppz=pz; have=true;
}

extern "C" void xg2_surffix(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    auto R = [&](uint32_t a) -> uint32_t { return *(uint32_t*)(rdram + (a & 0x1FFFFFFF)); };
    int rc = (int)R(0x80173C28); if (rc < 1) return; if (rc > 12) rc = 12;
    auto isn = [](uint32_t x){ return (x & 0x7F800000u) == 0x7F800000u && (x & 0x7FFFFFu) != 0; };
    for (int r = 0; r < rc; r++) {
        uint32_t addr = (0x80170880u + (uint32_t)r * 0x668u + 0x298u) & 0x1FFFFFFF;
        uint32_t* w = (uint32_t*)(rdram + addr);
        if (isn(w[0]) || isn(w[1]) || isn(w[2])) {
            w[0] = 0;            // 0.0f (X)
            w[1] = 0x3F800000;   // 1.0f (Y) -- the up vector, sensible default for a track surface
            w[2] = 0;            // 0.0f (Z)
            static int n = 0;
            if (n++ < 4) {
                printf("[surffix] racer %d: surface normal was NaN -> restored to (0,1,0)\n", r);
                fflush(stdout);
            }
        }
    }
    // CAMERA STRUCT SCRUB (robust defense-in-depth for the camera dispatcher NaN):
    // func_80097F10 normalizes a basis vector at lines 3090-3130 (sqrt.s + 3 div.s).
    // When the bike is parked, the basis is (0,0,0) -> sqrt(0)=0 -> 0/0=NaN -> cascades
    // to the eye field (0x80090EA0) -> eyeNaN=1. The eyeNaN check (app/main.cpp:2733) also
    // runs as a PREPEND on func_80097F10, so if we scrub the camera struct HERE (before the
    // body runs), the check sees a clean state. This is the same mechanism that makes
    // xg2_camfix work with XG2_NOFORCE=0, but always-on (no env gate) and no auto-generated
    // code touched. Scrub any NaN/inf in the camera struct (0x80090EA0, 0x228 bytes = 138 floats).
    {
        const uint32_t cam_start = 0x80090EA0;
        const uint32_t cam_end = cam_start + 0x228;
        static int cam_n = 0;
        for (uint32_t addr = cam_start; addr < cam_end; addr += 4) {
            uint32_t v = *(uint32_t*)(rdram + (addr & 0x1FFFFFFF));
            auto badf = [](uint32_t x){ return (x & 0x7F800000u) == 0x7F800000u; };
            if (badf(v)) {
                if (cam_n < 4) {
                    printf("[surffix-cam] off=+0x%X (addr=0x%08X) raw=0x%08X -> 0\n",
                           addr - cam_start, addr, v);
                }
                *(uint32_t*)(rdram + (addr & 0x1FFFFFFF)) = 0;  // scrub NaN/inf -> 0
            }
        }
        if (cam_n > 0) { cam_n++; fflush(stdout); }
    }
}


// NaN FIELD LOCALIZER (XG2_NANLOC): PREPEND on func_80097F10 (camera dispatcher).
// Scans the suspect bike regions and logs the first NaN field per frame. This is
// a diagnostic to identify WHERE the NaN is poisoning the chase-cam cascade.
// Regions scanned:
//   +0x000..+0x010: pos (x, y, z) + padding
//   +0x044..+0x080: vel (x, y, z) + angular vel
//   +0x0B8..+0x0D8: basis vectors (right, up, forward) -- chase cam reads these
//   +0x130..+0x170: pos/vel derivatives
//   +0x298..+0x2C8: surface normal + buffer (chase cam spring reads this)
// Gated by XG2_NANLOC env var (default OFF). Throttled to first 1 NaN per
// (region, offset) per frame so diverse cascades aren't hidden.
extern "C" void xg2_nanloc(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    static bool on = getenv("XG2_NANLOC") != nullptr;
    if (!on) return;
    auto R = [&](uint32_t a) -> uint32_t { return *(uint32_t*)(rdram + (a & 0x1FFFFFFF)); };
    int rc = (int)R(0x80173C28); if (rc < 1) return; if (rc > 12) rc = 12;
    // NaN OR infinity check: exponent all-1s (catches 0x7FC00000 NaN + 0x7F800000 +/-inf)
    auto bad = [](uint32_t x){ return (x & 0x7F800000u) == 0x7F800000u; };
    struct Region { const char* name; uint32_t start; uint32_t end; };
    static const Region regions[] = {
        {"pos",     0x000, 0x010},
        {"vel",     0x044, 0x080},
        {"basis",   0x0B8, 0x0D8},
        {"deriv",   0x130, 0x170},
        {"surface", 0x298, 0x2C8},
    };
    // Throttle: first 1 NaN per (region, offset) per frame -- logs the unique
    // poisoned fields, not the count. Catches diverse cascades across racers.
    uint32_t frame = R(0x80173D08);
    static uint32_t last_frame = 0;
    // Per-frame dedup: track which (region_idx, offset) we've already logged
    static uint32_t seen_frame = 0;
    static uint8_t seen_mask[5][16];  // 5 regions, up to 16 offsets each (0x30/4=12 max)
    if (frame != seen_frame) {
        seen_frame = frame;
        for (int i = 0; i < 5; i++) memset(seen_mask[i], 0, sizeof(seen_mask[i]));
    }
    for (int r = 0; r < rc; r++) {
        for (int ri = 0; ri < 5; ri++) {
            for (uint32_t off = regions[ri].start; off < regions[ri].end; off += 4) {
                uint32_t addr = (0x80170880u + (uint32_t)r * 0x668u + off) & 0x1FFFFFFF;
                uint32_t v = *(uint32_t*)(rdram + addr);
                if (bad(v)) {
                    int slot = (off - regions[ri].start) / 4;
                    if (slot < 16 && !seen_mask[ri][slot]) {
                        seen_mask[ri][slot] = 1;
                        printf("[nanloc] frame=%u racer=%d region=%s off=+0x%X raw=0x%08X\n",
                               frame, r, regions[ri].name, off, v);
                    }
                }
            }
        }
    }
    // Camera struct scan (0x80090EA0, 0x228 bytes = 138 floats). The bike-side
    // cascade is dead but eyeNaN=1 still fires -- the remaining NaN lives in
    // the global chase camera struct. Scan it to find which field.
    {
        const uint32_t cam_start = 0x80090EA0;
        const uint32_t cam_end = cam_start + 0x228;
        int cam_count = 0;  // local throttle: max 5 NaN per frame from camera struct
        for (uint32_t addr = cam_start; addr < cam_end; addr += 4) {
            uint32_t v = *(uint32_t*)(rdram + (addr & 0x1FFFFFFF));
            if (bad(v)) {
                if (cam_count < 5) {
                    printf("[nanloc] frame=%u region=camera off=+0x%X (addr=0x%08X) raw=0x%08X\n",
                           frame, addr - cam_start, addr, v);
                    cam_count++;
                }
            }
        }
    }
    fflush(stdout);
}


// RACE-CONFIG probe/override (PREPEND on func_800DE4B0, the config populator that switches on the mode
// config[0x16D8] to set racerCnt config[0x16E8]). Logs the mode it sees at populate time + the pre-call
// racerCnt, and (if XG2_RACEMODE=<n>) overrides the mode so we can find which race mode yields a real
// grid + racer placement. arg0 (ctx->r4) = the config struct pointer.
extern "C" void xg2_racecfg(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    // func_800DE4B0's a0 is the RACE-TYPE INDEX (the config-fill switches on it): Extreme Contest passes
    // 6 -> case 6 -> racerCnt=1. Override it (XG2_RACEMODE=<n>) to find a race-type that fills a real grid.
    static bool has = getenv("XG2_RACEMODE") != nullptr;
    static uint32_t forced = has ? (uint32_t)strtol(getenv("XG2_RACEMODE"), nullptr, 0) : 0;
    static int e = 0;
    if (e < 8) { printf("[racecfg] func_800DE4B0 raceType(a0)=%u%s\n", (uint32_t)ctx->r4, has ? " [overriding]" : ""); fflush(stdout); e++; }
    if (has) ctx->r4 = (gpr)(int32_t)forced;   // force a different race type
}

// Championship state machine (func_800DEE78, switches on mode D_80184580). Case 6-9 = Extreme Contest.
// First pass (unkB80<0) hardcodes racerCnt=1 + shows screen L800E1794; later pass reads unkB7C (field size).
// Log every call so we can see how many passes happen and what field values drive the race.
extern "C" void xg2_dee78(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    static int n = 0;
    auto rd = [&](uint32_t a){ return *(int32_t*)(rdram + (a & 0x1FFFFFFF)); };
    const uint32_t C = 0x80182EA8;              // config base
    int32_t mode  = rd(0x80184580);             // switch selector (= config+0x16D8 mirror)
    int32_t cmode = rd(C + 0x16D8);
    int32_t b6c   = rd(C + 0xB6C);              // class/difficulty?
    int32_t b78   = rd(C + 0xB78);
    int32_t b7c   = rd(C + 0xB7C);              // field size (used on later pass)
    int32_t b80   = rd(C + 0xB80);              // championship race index (-1 first)
    int32_t b84   = rd(C + 0xB84);
    int32_t e8    = rd(C + 0x16E8);             // racerCnt source
    if (n < 24) {
        printf("[dee78] call#%d mode=%d cmode=%d B6c=%d B78=%d B7c=%d B80=%d B84=%d 16E8=%d\n",
               n, mode, cmode, b6c, b78, b7c, b80, b84, e8);
        fflush(stdout);
    }
    n++;
}

extern "C" void xg2_hudstate(uint8_t* rdram, recomp_context* ctx, const char* tag) {
    (void)ctx;
    static int n = 0;
    if (n >= 24) return;
    auto rd = [&](uint32_t a) { return *(uint32_t*)(rdram + (a & 0x1FFFFFFFu)); };
    printf("[hudstate] %-10s mode=%X BC=%X CC=%X C0=%X D4=%X 4A9C=%X 6510=%X 6544=%X\n",
           tag, rd(0x80184580u), rd(0x800E64BCu), rd(0x800E64CCu), rd(0x800E64C0u),
           rd(0x800E64D4u), rd(0x800E4A9Cu), rd(0x800E6510u), rd(0x800E6544u));
    fflush(stdout);
    n++;
}

extern "C" void xg2_contestmode(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    static bool on = getenv("XG2_CONTESTMODE") != nullptr;
    if (!on || (uint32_t)ctx->r5 != 6u) return;
    ctx->r5 = 0xEu;
    printf("[contestmode] menu Extreme Contest a1 6 -> E\n");
    fflush(stdout);
}

// Race launch (func_8005FF44) + race init (func_80052F5C): log IF/WHEN the actual race starts, and
// with what racerCnt/mode. Tells us whether we're stuck on the setup menu or launching a broken race.
extern "C" void xg2_racephase(uint8_t* rdram, recomp_context* ctx, const char* tag) {
    (void)ctx;
    static int n = 0;
    auto rd = [&](uint32_t a){ return *(int32_t*)(rdram + (a & 0x1FFFFFFF)); };
    auto wr = [&](uint32_t a, int32_t v){ *(int32_t*)(rdram + (a & 0x1FFFFFFF)) = v; };
    // Decomp-guided fix: race config writes cfg+0x16E8, but live racerCnt (0x80173C28) can be
    // reset to zero during menu/screen transitions before race init consumes it. Sync once at
    // launch/init when cfg has a sane value and live count is still zero.
    int32_t live = rd(0x80173C28);
    int32_t cfg_cnt = rd(0x80182EA8 + 0x16E8);
    if (live == 0 && cfg_cnt > 0 && cfg_cnt <= 12 && (strcmp(tag, "LAUNCH") == 0 || strcmp(tag, "RACEINIT") == 0)) {
        wr(0x80173C28, cfg_cnt);
        static int rs = 0;
        if (rs++ < 6) {
            printf("[racecnt-fix] synced live racerCnt <- cfg16E8 (%d) at %s\n", cfg_cnt, tag);
            fflush(stdout);
        }
        live = cfg_cnt;
    }
    if (n < 16) {
        printf("[%s] racerCnt(73C28)=%d mode(84580)=%d cfg16E8=%d cfg16D8=%d\n",
               tag, live, rd(0x80184580), cfg_cnt, rd(0x80182EA8 + 0x16D8));
        fflush(stdout);
    }
    n++;
}

// Watch known reset sites for D_80173C28 (live racer count) so we can identify which transition
// path zeroes it after config has been populated.
extern "C" void xg2_rcnt_reset_watch(uint8_t* rdram, recomp_context* ctx, const char* site) {
    auto rd = [&](uint32_t a){ return *(int32_t*)(rdram + (a & 0x1FFFFFFF)); };
    static int n = 0;
    if (n < 24) {
        printf("[rcnt-reset] site=%s racerCnt(73C28)=%d cfg16E8=%d mode=%d cfg16D8=%d a0=0x%08X ra=0x%08X\n",
               site, rd(0x80173C28), rd(0x80182EA8 + 0x16E8), rd(0x80184580),
               rd(0x80182EA8 + 0x16D8), (uint32_t)ctx->r4, (uint32_t)ctx->r31);
        fflush(stdout);
    }
    n++;
}

// Screen/state manager (func_800C9138). arg0 = screen descriptor pointer; log which screen each
// transition targets so we can tell whether Extreme Contest lands on a menu screen or the race state.
extern "C" void xg2_screen(uint8_t* rdram, recomp_context* ctx) {
    (void)rdram;
    static int n = 0;
    if (n < 32) {
        printf("[screen] func_800C9138 arg0=0x%08X arg1=%d\n", (uint32_t)ctx->r4, (int32_t)ctx->r5);
        fflush(stdout);
    }
    n++;
}

extern "C" int xg2_f4ac_guard(uint8_t* rdram, recomp_context* ctx) {
    static int nlog = 0, nok = 0;
    auto rd = [&](uint32_t a){ return *(uint32_t*)(rdram + (a & 0x1FFFFFFF)); };
    uint32_t s3 = (uint32_t)ctx->r4;
    // (bundle-base write-watch disabled — it already pinned the 0x74 clobber to the LHUF decode,
    // now fixed; leaving it armed just catches legit relocation writes and adds noise.)
    if (s3 < 0x80000000u || s3 >= 0x80800000u) { if (nlog++ < 8) { printf("[f4ac] bad s3=0x%08X\n", s3); fflush(stdout); } return 1; }
    uint32_t cnt = rd(s3 + 0x58), recoff = rd(s3 + 0x50), nodeoff = rd(s3 + 0x160), base = (uint32_t)ctx->r5;
    // A valid scene asset has a sane record count and file offsets (24-bit, pre-relocation < 16MB).
    // Reject garbage/aliased pointers (e.g. text data 0x74747474="tttt") and half-loaded assets.
    int garbage = (cnt > 0x10000u) || (recoff > 0x01000000u) || (nodeoff > 0x01000000u);
    if (garbage || (cnt != 0 && recoff == 0)) {
        if (nlog++ < 4) {
            printf("[f4ac] SKIP %s s3=0x%08X count=%u recoff=0x%X nodeoff=0x%X base=0x%08X ra=0x%08X\n", garbage?"garbage":"half-loaded", s3, cnt, recoff, nodeoff, base, (uint32_t)ctx->r31); fflush(stdout);
            // hexdump 64 bytes at s3 + measure how far the 0x74 (or whatever) fill extends around it
            printf("    dump @0x%08X:", s3); for (int k=0;k<16;k++) printf(" %08X", rd(s3+k*4)); printf("\n");
            uint8_t* p = rdram; auto by=[&](uint32_t a){ return p[(a & 0x1FFFFFFF) ^ 3]; };
            uint8_t fv = by(s3); uint32_t lo=s3, hi=s3;
            while (lo>0x80300000u && by(lo-1)==fv) lo--; while (hi<0x803F0000u && by(hi)==fv) hi++;
            printf("    fillbyte=0x%02X extends [0x%08X..0x%08X) len=0x%X\n", fv, lo, hi, hi-lo); fflush(stdout);
            // map where valid data actually is: dump the recomp's race-asset decompress targets.
            for (uint32_t a : {0x80277E60u,0x8027C130u,0x80287B40u,0x8028FD30u,0x8036E2E0u}) {
                printf("    chk 0x%08X:", a); for (int k=0;k<6;k++) printf(" %08X", rd(a+k*4)); printf("\n");
            }
            fflush(stdout);
        }
        return 1;
    }
    if (nok++ < 6) { printf("[f4ac] ok s3=0x%08X count=%u recoff=0x%X nodeoff=0x%X base=0x%08X\n", s3, cnt, recoff, nodeoff, base); fflush(stdout); }
    return 0;
}

// Diagnostic: func_8005B224 LHUF decompress. Log src/dest/size for calls touching the pool, so we
// see whether the string table (resource 0x4E) really decodes to 0x800E6E40 and with what size.
extern "C" void xg2_dbg_lhuf(uint8_t* rdram, recomp_context* ctx) {
    static int n = 0;
    static int dump_strtab_next = 0;
    auto rd = [&](uint32_t a){ return *(uint32_t*)(rdram + (a & 0x1FFFFFFF)); };
    uint32_t src=(uint32_t)ctx->r4, dst=(uint32_t)ctx->r5, sz=(uint32_t)ctx->r6;
    int inpool = (dst >= 0x800E6E40u && dst < 0x800F8000u);
    // also surface any LHUF decode that lands in/over the race bundle region (0x80360000-0x80373000)
    // or overflows into it — this is the call clobbering the bundle at 0x8036E2E0 with 0x74 garbage.
    if (dst < 0x80373000u && dst + sz > 0x80360000u) {
        printf("[lhuf-BUNDLE] src=0x%08X dest=0x%08X size=0x%X  (end=0x%08X) ra=0x%08X\n", src, dst, sz, dst+sz, (uint32_t)ctx->r31);
        fflush(stdout);
    }
    // On the call right AFTER the string-table decode, dump 0x800E6E40 (freshly decoded) to see if
    // it's correct (decoder OK -> later clobber) or garbage (decoder bug). Expect 000004fc 0000050a...
    if (dump_strtab_next) {
        dump_strtab_next = 0;
        printf("  [post-decode 0x800E6E40] words 0..7:");
        for (int i = 0; i < 8; i++) printf(" %08X", rd(0x800E6E40 + i*4));
        printf("\n  [post-decode words 0xEA..0xF0]:");
        for (int i = 0xEA; i <= 0xF0; i++) printf(" %08X", rd(0x800E6E40 + i*4));
        printf("\n");
    }
    if (dst == 0x800E6E40u) dump_strtab_next = 1;
    if (n++ < 40 || inpool) {
        printf("[lhuf] src=0x%08X dest=0x%08X size=0x%X%s\n", src, dst, sz, inpool?" INPOOL":"");
        fflush(stdout);
    }
}

// Diagnostic: func_80061894(id) string-table lookup. handle=D_80092B78(lhu, big-endian half);
// base=resolve(handle)=table[base].value; result = base + word[base + id*4]. Crash: one lookup
// returns garbage -> func_80065618 reads it. Log id, handle, base, off, result; flag bad result.
extern "C" void xg2_dbg_strtab(uint8_t* rdram, recomp_context* ctx) {
    static int n = 0;
    auto rd = [&](uint32_t a){ return *(uint32_t*)(rdram + (a & 0x1FFFFFFF)); };
    auto inram = [](uint32_t a){ return a >= 0x80000000u && a < 0x80800000u; };
    uint32_t id = (uint32_t)ctx->r4;
    uint32_t handle = (rd(0x80092B78) >> 16) & 0xFFFFu;
    uint32_t tb = rd(0x801823D0);
    uint32_t base = (inram(tb)) ? rd(tb + handle*8) : 0;
    uint32_t off = inram(base) ? rd(base + id*4) : 0xBAD;
    uint32_t res = base + off;
    int bad = !inram(res);
    if (bad || n++ < 4) {
        printf("[strtab] id=0x%X handle=0x%X base=0x%08X off=0x%X result=0x%08X%s\n",
               id, handle, base, off, res, bad?" <<BAD":"");
        static int dumped = 0;
        if (!dumped && inram(base)) {
            dumped = 1;
            printf("  [strtab table @0x%08X] words 0..15:", base);
            for (int i = 0; i < 16; i++) printf(" %08X", rd(base + i*4));
            printf("\n  [strtab table words 0x94..0x99]:");
            for (int i = 0x94; i <= 0x99; i++) printf(" %08X", rd(base + i*4));
            printf("\n");
        }
        fflush(stdout);
    }
}

// FORCE-RENDER EXPERIMENT: the main loop's frame state machine never opens the render gate (s2/s3
// buffer flags stay closed), so cmd 0x17 (render) is never sent to the id4 render thread. Bypass it:
// directly send the prebuilt render-command message D_80174C00 (type 0x17) to the id4 thread's queue
// D_80174730 each frame. If the scene is set up, this should make func_8006D1EC/func_8006C128 build
// a DL -> pixels. Called from a per-frame PREPEND (func_8005C538).
extern "C" void osSendMesg_recomp(uint8_t* fwd_rdram, recomp_context* fwd_ctx);
extern "C" void xg2_force_render(uint8_t* rdram) {
    static int n = 0;
    if ((n++ & 1)) return;                 // ~half rate to avoid flooding the id4 queue
    recomp_context tc; memset(&tc, 0, sizeof tc);
    tc.r4 = (gpr)(int32_t)0x80174730u;     // id4 render-thread message queue
    tc.r5 = (gpr)(int32_t)0x80174C00u;     // prebuilt msg with type 0x17 (render)
    tc.r6 = 0;                             // OS_MESG_NOBLOCK
    osSendMesg_recomp(rdram, &tc);
}

// INPUT INJECTION (OPT-IN via XG2_AUTOPRESS=1 — default OFF since 2026-07-07): pulse START+A into
// every controller read (8 polls on / 8 off) so unattended test runs advance past the pak dialog,
// menus and "press start" prompts on their own. Was ALWAYS-ON during bring-up, which auto-navigated
// menus, confirmed items the player was still browsing, and spawned two counter-hacks (main-menu
// pinning, in-race START suppression). Manual play must get a clean pass-through.
extern "C" void osContGetReadData_recomp(uint8_t* rdram, recomp_context* ctx);
extern "C" void xg2_osContGetReadData(uint8_t* rdram, recomp_context* ctx) {
    uint32_t pad = (uint32_t)ctx->r4;
    osContGetReadData_recomp(rdram, ctx);
    static bool autopress = getenv("XG2_AUTOPRESS") != nullptr;
    if (!autopress) return;
    static int c = 0;
    bool press = ((c++ / 8) & 1) == 0;
    if (press && pad >= 0x80000000u && pad < 0x80800000u) {
        uint16_t* btn = (uint16_t*)(rdram + ((pad ^ 2) & 0x1FFFFFFF));
        *btn |= 0x9000;  // START(0x1000) | A(0x8000)
    }
}

// Oracle-driven: real HW shows the id4 render thread idle in osRecvMesg (race-init RETURNED). On the
// recomp race-init doesn't return -> it blocks on some osRecvMesg. Wrap osRecvMesg (func_8007CD08):
// log the caller RA + queue when RA is in the race-init/id4-thread range [0x80052000,0x80056000].
// The LAST logged call before the thread sleeps forever = the blocking point.
extern "C" void osRecvMesg_recomp(uint8_t* rdram, recomp_context* ctx);
// Message ring buffer for deadlock diagnosis. Records the last N osSendMesg/osRecvMesg ops across ALL
// queues (not just the render trio) with a monotonic sequence + the game-thread sp, so when the core
// freezes we can dump the tail and see which thread blocked on which empty queue and who never sent.
struct MsgEv { uint32_t seq; char op; uint32_t q; uint32_t msg; uint32_t type; uint32_t sp; int r2; };
static MsgEv g_msgring[128];
static std::atomic<uint32_t> g_msgseq{0};
static void msgring_push(char op, uint32_t q, uint32_t msg, uint32_t type, uint32_t sp, int r2) {
    uint32_t s = g_msgseq.fetch_add(1);
    g_msgring[s & 127] = MsgEv{ s, op, q, msg, type, sp, r2 };
}
static const char* qname(uint32_t q) {
    return q==0x80174708u?"main":q==0x80174BD0u?"id4":q==0x80174730u?"id5":"?";
}

extern "C" void xg2_osRecvMesg(uint8_t* rdram, recomp_context* ctx) {
    uint32_t mq = (uint32_t)ctx->r4;
    if (mq < 0x80000000u || mq >= 0x80800000u) {
        // The thread's queue-pointer register is intermittently 0 even though memory holds the correct
        // value (recomp thread register-corruption). Recover each thread's OWN queue from its arg
        // struct, picked by stack pointer: id5 render thread (sp~0x80178440) -> D_80181E40[4]=&D_80174730;
        // id4 thread (sp~0x8017BE18) -> D_8017CCC0[4]=&D_80174BD0. (Blindly using id4's queue would
        // mis-route the id5 render thread's recv and starve the render pipeline -> black screen.)
        auto rd = [&](uint32_t a){ return *(uint32_t*)(rdram + (a & 0x1FFFFFFF)); };
        uint32_t sp = (uint32_t)ctx->r29;
        uint32_t argq = (sp != 0 && sp < 0x8017A000u) ? rd(0x80181E44)   // id5 render thread
                                                      : rd(0x8017CCC4);  // id4 thread (default)
        static int n = 0;
        n++;
        // Log every 64th recovery (plus the first 16) so we can see the sp descent over the whole run,
        // not just the start. sp descending each recovery = the id4 loop is recursing without unwinding.
        if (n <= 16 || n % 64 == 0) { printf("[recv] NULL mq recovered #%d -> 0x%08X (sp=0x%08X, %s) ra=0x%08X\n",
                               n, argq, sp, (sp && sp < 0x8017A000u) ? "id5/render" : "id4", (uint32_t)ctx->r31); fflush(stdout); }
        // Fingerprint the corruption: dump the full GPR set the first few times. Which registers are
        // garbage vs valid tells us WHERE the corruption comes from (fresh/wrong ctx vs a specific path).
        if (n <= 3) {
            printf("[recv-ctx#%d] r1=%08X r2=%08X r3=%08X a0=%08X a1=%08X a2=%08X a3=%08X\n"
                   "           t0=%08X t1=%08X t2=%08X t3=%08X t4=%08X t5=%08X t6=%08X t7=%08X\n"
                   "           s0=%08X s1=%08X s2=%08X s3=%08X s4=%08X s5=%08X s6=%08X s7=%08X\n"
                   "           t8=%08X t9=%08X gp=%08X sp=%08X fp=%08X ra=%08X\n",
                   n, (uint32_t)ctx->r1,(uint32_t)ctx->r2,(uint32_t)ctx->r3,(uint32_t)ctx->r4,
                   (uint32_t)ctx->r5,(uint32_t)ctx->r6,(uint32_t)ctx->r7,
                   (uint32_t)ctx->r8,(uint32_t)ctx->r9,(uint32_t)ctx->r10,(uint32_t)ctx->r11,
                   (uint32_t)ctx->r12,(uint32_t)ctx->r13,(uint32_t)ctx->r14,(uint32_t)ctx->r15,
                   (uint32_t)ctx->r16,(uint32_t)ctx->r17,(uint32_t)ctx->r18,(uint32_t)ctx->r19,
                   (uint32_t)ctx->r20,(uint32_t)ctx->r21,(uint32_t)ctx->r22,(uint32_t)ctx->r23,
                   (uint32_t)ctx->r24,(uint32_t)ctx->r25,(uint32_t)ctx->r28,(uint32_t)ctx->r29,
                   (uint32_t)ctx->r30,(uint32_t)ctx->r31);
            // N64 stack walk: any word in [sp, sp+0x300) that looks like a code address is (almost
            // certainly) a saved $ra -> reconstructs the game-side call chain of this corrupted recv.
            if (sp >= 0x80000000u && sp < 0x80800000u) {
                printf("[recv-stk#%d]", n);
                for (uint32_t a = sp; a < sp + 0x300 && a < 0x80800000u; a += 4) {
                    uint32_t v = rd(a);
                    if (v >= 0x8004BA20u && v < 0x8016C1C4u)
                        printf(" +%X:%08X", a - sp, v);
                }
                printf("\n"); fflush(stdout);
            }
        }
        if (argq >= 0x80000000u && argq < 0x80800000u) { ctx->r4 = (gpr)(int32_t)argq; mq = argq; osRecvMesg_recomp(rdram, ctx); goto logrecv; }
        ctx->r2 = (gpr)(int32_t)-1;
        return;
    }
    // Reference: first few HEALTHY id4 recvs (valid mq register), to compare sp/ra against the
    // corrupted ones. On a healthy iteration ra should be a code address (0x800xxxxx) and sp stable.
    if (mq == 0x80174BD0u) {
        static int h = 0;
        if (h++ < 4) { printf("[recv-good#%d] id4 mq=0x%08X sp=0x%08X ra=0x%08X\n",
                              h, mq, (uint32_t)ctx->r29, (uint32_t)ctx->r31); fflush(stdout); }
    }
    osRecvMesg_recomp(rdram, ctx);
logrecv:
    {   // ring-record every recv: r2==0 got a message, r2==-1 returned empty (non-blocking) / would block
        auto rd2 = [&](uint32_t a){ return (a>=0x80000000u&&a<0x80800000u)?*(uint32_t*)(rdram+(a&0x1FFFFFFF)):0xBADu; };
        uint32_t a1 = (uint32_t)ctx->r5;
        uint32_t rmsg = ((int32_t)ctx->r2==0) ? rd2(a1) : 0;
        msgring_push('R', mq, rmsg, rmsg?rd2(rmsg):0, (uint32_t)ctx->r29, (int)(int32_t)ctx->r2);
    }
    // Log messages received on the render queues (id4 D_80174BD0, id5 D_80174730): the received OSMesg
    // is written to *a1 (ctx->r5); the game's msg type is [*a1 + 0]. Shows if the render cmd arrives.
    if ((mq == 0x80174BD0u || mq == 0x80174730u) && (int32_t)ctx->r2 == 0) {
        auto rd = [&](uint32_t a){ return *(uint32_t*)(rdram + (a & 0x1FFFFFFF)); };
        uint32_t a1 = (uint32_t)ctx->r5;
        uint32_t msg = (a1 >= 0x80000000u && a1 < 0x80800000u) ? rd(a1) : 0xBAD;
        uint32_t type = (msg >= 0x80000000u && msg < 0x80800000u) ? rd(msg) : 0xBAD;
        static int n = 0;
        if (n++ < 40) { printf("[recvmsg] q=0x%08X (%s) msg=0x%08X type=0x%X\n",
                               mq, mq==0x80174BD0u?"id4":"id5", msg, type); fflush(stdout); }
    }
    // FRAME-CAP EXPERIMENT (XG2_FPSCAP): the id4 frame loop (func_80053F00) processes one frame per
    // message received on its queue (0x80174BD0), but id3 sends those faster than 60Hz (not VI-synced),
    // so the race sim (D_80091E74) free-runs at ~300fps and the countdown window slams shut. Pace the
    // id4 recv to 60Hz here. NOTE: this sleeps in game-thread context (holds the cooperative baton), so
    // it may starve the render thread -> stutter; it's a measurement, not a final fix.
    static bool fpscap = getenv("XG2_FPSCAP") != nullptr;
    if (fpscap && mq == 0x80174BD0u && (int32_t)ctx->r2 == 0) {
        using clk = std::chrono::steady_clock;
        static clk::time_point next = clk::now();
        auto now = clk::now();
        if (now < next) std::this_thread::sleep_for(next - now);
        next = (now < next ? next : now) + std::chrono::microseconds(16667);  // 60 Hz
    }
}

// Log sends to the render/thread queues (main D_80174708, id4 D_80174BD0, id5 D_80174730) with the
// message's type field, to trace the render-command flow. Called from the func_8007CE48 PREPEND.
extern "C" void xg2_send_log(uint8_t* rdram, recomp_context* ctx) {
    // Spy on osSendMesg(a0=queue, a1=msg, a2=flag, a3=block).
    uint32_t q   = (uint32_t)ctx->r4;
    uint32_t msg = (uint32_t)ctx->r5;
    uint32_t flg = (uint32_t)ctx->r6;

    // D_80174730 = id5 render-queue. The main loop pushes cmd 0x17 here to
    // ask the render worker to run a scene. If we never see this, the render
    // worker is starving -> black screen.
    if (q == 0x80174730u && getenv("XG2_SENDLOG")) {
        uint32_t phase = *(uint32_t*)(rdram + (0x80181E48 & 0x1FFFFFFF));
        printf("[sendlog] osSendMesg to D_80174730! msg=0x%08X flag=%u phase=%u\n",
               msg, flg, phase);
        fflush(stdout);
    }
}


// Diagnostic: observe func_8005566C's render-gate registers. func_8006CF98 is called at 0x80055D9C
// (right before the s2/s3 render gate at 0x80055DEC) within the type-2 frame handler. The recomp
// shares ONE context per thread, so at this callee's entry ctx->r18/r19/r21/r22 still hold the
// caller's $s2/$s3/$s5/$s6 (callee-saved, not yet clobbered). s2 must be 0 or 0x10 to render.
extern "C" void xg2_dbg_s2s3(uint8_t* rdram, recomp_context* ctx) {
    static int n = 0; if (n++ > 40) return;
    printf("[s2s3] s2=0x%X s3=0x%X s5=%d s6=%d\n",
           (uint32_t)ctx->r18, (uint32_t)ctx->r19, (int)(int32_t)ctx->r21, (int)(int32_t)ctx->r22);
    fflush(stdout);
}

// Diagnostic: log every osSendMesg to the MAIN-LOOP queue D_80174708 (0x80174708). The main loop
// (func_8005566C) blocks on it and dispatches msg types 1-0x1C; the render command (0x17) to the id4
// thread only fires after task-done events arrive here. Shows which events the main loop receives.
extern "C" void osSendMesg_recomp(uint8_t* rdram, recomp_context* ctx);
extern "C" void xg2_osSendMesg(uint8_t* rdram, recomp_context* ctx) {
    uint32_t mq = (uint32_t)ctx->r4, msg = (uint32_t)ctx->r5;
    if (mq == 0x80174708u) {
        static int n = 0;
        uint32_t type = (msg>=0x80000000u && msg<0x80800000u) ? *(uint32_t*)(rdram+(msg&0x1FFFFFFF)) : 0xBAD;
        if (n++ < 120) { printf("[mq708] msg type=0x%X (msg=0x%08X)\n", type, msg); fflush(stdout); }
    }
    osSendMesg_recomp(rdram, ctx);
}

// Diagnostic: func_800AB970(a0=ROM src, a1=dest) loads the B1 asset bundle. Log a0 and compare the
// 0x18-byte header the game reads from RDRAM[a0] vs the REAL ROM header. If a0 >= 8MB and func_8005AB80
// isn't staged, the header (tag/dsize) is garbage -> wrong codec -> garbage bundle -> garbage offsets.
extern "C" void xg2_dbg_b1bundle(uint8_t* rdram, recomp_context* ctx) {
    static int n = 0; if (n++ > 4) return;
    uint32_t a0 = (uint32_t)ctx->r4, off = a0 & 0x1FFFFFFF;
    printf("[b1] func_800AB970 a0=0x%08X (off=0x%X %s)\n", a0, off, off>=0x800000u?"ROM>8MB":"in-RDRAM");
    auto romspan = recomp::get_rom();
    if (off < romspan.size()) { printf("  [b1 ROM hdr]:"); for(int i=0;i<24;i++) printf(" %02X", romspan[off+i]); printf("\n"); }
    fflush(stdout);
}

// Diagnostic: at func_800ABD7C (asset copy from the B1 bundle) log the bundle base (*D_8018D828),
// the source ptr (the descriptor's computed src) and the size, to see whether the BASE is bad or
// the per-asset offset/size entries are garbage.
extern "C" void xg2_dbg_b1asset(uint8_t* rdram, recomp_context* ctx) {
    static int n = 0; if (n++ > 6) return;
    auto rd = [&](uint32_t a){ return *(uint32_t*)(rdram + (a & 0x1FFFFFFF)); };
    uint32_t base = rd(0x8018D828);
    printf("[b1asset] a0(id)=0x%X bundleBase(*D_8018D828)=0x%08X | bundle@0x8036E2E0 words:", (uint32_t)ctx->r4, base);
    for (int i=0;i<8;i++) printf(" %08X", rd(0x8036E2E0 + i*4));
    printf("\n");
    fflush(stdout);
}

// Diagnostic: func_8005AC70 LZSS decompress(a0=src, a1=dest, a2=decompSize, a3=srcSize). It overran
// its dest block into the pool header. Log args, flag when [dest,dest+size) is in the pool and the
// dest looks too small (would cross a free-block boundary). Helps see the alloc/size mismatch.
extern "C" void xg2_dbg_lzss(uint8_t* rdram, recomp_context* ctx) {
    static int n = 0;
    uint32_t src=(uint32_t)ctx->r4, dst=(uint32_t)ctx->r5, dsz=(uint32_t)ctx->r6, ssz=(uint32_t)ctx->r7;
    int inpool = (dst >= 0x800E6E40u && dst < 0x8016C1C8u);
    if (n++ < 40 || inpool) {
        printf("[lzss] src=0x%08X dest=0x%08X decompSize=0x%X srcSize=0x%X%s\n",
               src, dst, dsz, ssz, inpool?" INPOOL":"");
        fflush(stdout);
    }
}

// Diagnostic: func_8009DC54 zeroes a FIXED 0x9C0 bytes (24 structs x 0x68) at a0. If a0 points into
// a pool block smaller than 0x9C0, it overruns and clobbers the next free-block header (-> size 0 ->
// pool alloc fails -> NULL handle -> crash). Log every call's a0 and flag ones near the pool head.
extern "C" void xg2_dbg_dc54(uint8_t* rdram, recomp_context* ctx) {
    static int n = 0;
    auto rd = [&](uint32_t a){ return *(uint32_t*)(rdram + (a & 0x1FFFFFFF)); };
    uint32_t a0 = (uint32_t)ctx->r4;
    uint32_t ph = rd(0x801823DC);
    int inpool = (a0 >= 0x800E6E40u && a0 < 0x8016C1C8u);
    uint32_t end = a0 + 0x9C0u;
    int hitshead = (ph >= a0 && ph < end);   // would the 0x9C0 zero reach/cross the free head?
    if ((n++ < 24) || hitshead) {
        printf("[dc54] a0=0x%08X zero->0x%08X poolHead=0x%08X%s%s ra=0x%08X\n",
               a0, end, ph, inpool?" INPOOL":"", hitshead?" <<CLOBBERS-HEAD":"", (uint32_t)ctx->r31);
        fflush(stdout);
    }
}

// Diagnostic: count how many times the lazy primary-heap init fires (D00/D04 found virgin).
// If >1, the heap was RESET (func_8004D420) and we re-handed-out base 0x800B55C0 -> the new
// allocations collide with the still-live handle table at 0x800B55C0 (= the wall#3 p4 crash).
extern "C" void xg2_dbg_heapinit(uint32_t reqsize) {
    static int n = 0;
    n++;
    printf("[heapinit] lazy primary-heap init FIRED #%d (this alloc req=0x%X)\n", n, reqsize);
    fflush(stdout);
}

// Diagnostic: log memcpy calls with an absurd size (a corrupted descriptor -> garbage length).
extern "C" void xg2_dbg_badcopy(uint32_t dst, uint32_t src, uint32_t sz) {
    static int n = 0;
    if (n++ < 40) {
        const char* tag = (dst >= 0x80440000u && dst < 0x80450000u) ? "BUF" : "HUGE";
        uint32_t end = dst + sz;
        int covers = (0x80449DF4u >= dst && 0x80449DF4u < end);
        printf("[badcopy:%s] dst=0x%08X src=0x%08X sz=0x%08X end=0x%08X covers80449DF4=%d\n",
               tag, dst, src, sz, end, covers);
        // For the real (non-empty) buffer copy that covers the bad node, dump the SOURCE
        // decoded bytes at the header and at the +0x9BF4 node offset to see if the decode
        // is truncated/garbage there.
        if (covers && sz != 0 && g_rdram && src >= 0x80000000u && src < 0x80800000u) {
            auto rd = [&](uint32_t a)->uint32_t {
                uint32_t off = a - 0x80000000u;
                uint8_t* p = g_rdram + off;
                return (uint32_t)p[0]<<24 | (uint32_t)p[1]<<16 | (uint32_t)p[2]<<8 | p[3];
            };
            printf("  [src hdr  ] %08X %08X %08X %08X\n", rd(src), rd(src+4), rd(src+8), rd(src+12));
            uint32_t node = src + 0x9BF4u;
            printf("  [src+9BF4 ] %08X %08X %08X %08X\n", rd(node), rd(node+4), rd(node+8), rd(node+12));
            // scan backwards from the node for the last all-zero (likely the real decode end)
            uint32_t lastnz = src;
            for (uint32_t a = src; a < node + 0x40u; a += 4) if (rd(a) != 0) lastnz = a;
            printf("  [src lastnz<node+40] 0x%08X (off 0x%X)\n", lastnz, lastnz - src);
        }
        fflush(stdout);
    }
}

// Controller Pak. The game's own libultra pak code (osPfsInitPak, osPfsReadWriteFile, ...) talks to
// the pak through raw PIF command blocks, so the pak is emulated at that level: a 32 KB image per
// controller port, kept as controllerpak_<port>.mpk (the Mupen64Plus layout) in the save folder.
namespace {
    constexpr size_t kPakSize = 0x8000;
    constexpr size_t kPakBlock = 32;

    struct ControllerPak {
        bool loaded = false;
        std::vector<uint8_t> data;
    };

    ControllerPak g_paks[4];
    uint8_t g_pif_ram[64];

    std::filesystem::path pak_path(int port)
    {
        return ultramodern::get_save_base_path() / ("controllerpak_" + std::to_string(port + 1) + ".mpk");
    }

    // A blank, formatted pak: label, ID block and its three backups, then both inode tables.
    void format_pak(std::vector<uint8_t>& pak)
    {
        static const uint8_t id_block[28] = {
            0xFF, 0xFF, 0xFF, 0xFF, 0x05, 0x1A, 0x5F, 0x13, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
            0x00, 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00, 0x01, 0x01, 0x00,
        };

        pak.assign(kPakSize, 0);

        for (size_t i = 0; i < 32; i++) {
            pak[i] = uint8_t(i);
        }

        pak[0] = 0x81;

        uint16_t sum = 0;

        for (size_t i = 0; i < 28; i += 2) {
            sum = uint16_t(sum + ((id_block[i] << 8) | id_block[i + 1]));
        }

        const uint16_t inverse = uint16_t(0xFFF2 - sum);

        for (size_t offset : { 0x20, 0x60, 0x80, 0xC0 }) {
            std::memcpy(&pak[offset], id_block, sizeof(id_block));
            pak[offset + 28] = uint8_t(sum >> 8);
            pak[offset + 29] = uint8_t(sum);
            pak[offset + 30] = uint8_t(inverse >> 8);
            pak[offset + 31] = uint8_t(inverse);
        }

        for (size_t page : { 1, 2 }) {
            uint8_t* inodes = &pak[page * 256];

            inodes[1] = 0x71;

            for (size_t i = 5; i < 128; i++) {
                inodes[i * 2 + 1] = 0x03;
            }
        }
    }

    ControllerPak& pak_for(int port)
    {
        ControllerPak& pak = g_paks[port];

        if (pak.loaded) {
            return pak;
        }

        pak.loaded = true;
        pak.data.assign(kPakSize, 0);

        std::ifstream in(pak_path(port), std::ios::binary);

        if (!in.is_open() || !in.read(reinterpret_cast<char*>(pak.data.data()), kPakSize)) {
            format_pak(pak.data);
        }

        return pak;
    }

    void pak_write_block(int port, uint16_t address, const uint8_t* block)
    {
        ControllerPak& pak = pak_for(port);
        const std::filesystem::path path = pak_path(port);

        std::memcpy(&pak.data[address], block, kPakBlock);

        if (!std::filesystem::exists(path)) {
            std::error_code ec;
            std::filesystem::create_directories(path.parent_path(), ec);
            std::ofstream create(path, std::ios::binary);
            create.write(reinterpret_cast<const char*>(pak.data.data()), kPakSize);
            return;
        }

        std::fstream out(path, std::ios::binary | std::ios::in | std::ios::out);

        out.seekp(address);
        out.write(reinterpret_cast<const char*>(block), kPakBlock);
    }

    // The joybus data CRC (polynomial 0x85) the PIF returns after every pak read and write.
    uint8_t pak_data_crc(const uint8_t* data)
    {
        uint8_t crc = 0;

        for (size_t i = 0; i <= kPakBlock; i++) {
            for (int mask = 0x80; mask >= 1; mask >>= 1) {
                const uint8_t tap = (crc & 0x80) ? 0x85 : 0x00;

                crc = uint8_t(crc << 1);

                if (i != kPakBlock && (data[i] & mask)) {
                    crc |= 1;
                }

                crc ^= tap;
            }
        }

        return crc;
    }

    void run_pif_command(int port, uint8_t* rx_byte, const uint8_t* cmd, uint8_t* resp)
    {
        const auto device = ultramodern::get_connected_device_info(port);
        const bool connected = device.connected_device == ultramodern::input::Device::Controller;
        const bool has_pak = connected && device.connected_pak == ultramodern::input::Pak::ControllerPak;

        if (!connected) {
            *rx_byte |= 0x80;
            return;
        }

        switch (cmd[0]) {
            case 0x00:
            case 0xFF:
                resp[0] = 0x05;
                resp[1] = 0x00;
                resp[2] = has_pak ? 0x01 : 0x02;
                break;

            case 0x01:
                std::memset(resp, 0, 4);
                break;

            case 0x02: {
                const uint16_t address = uint16_t(((cmd[1] << 8) | cmd[2]) & 0xFFE0);

                if (has_pak && address < kPakSize) {
                    std::memcpy(resp, &pak_for(port).data[address], kPakBlock);
                }
                else {
                    std::memset(resp, 0, kPakBlock);
                }

                resp[kPakBlock] = has_pak ? pak_data_crc(resp) : uint8_t(~pak_data_crc(resp));
                break;
            }

            case 0x03: {
                const uint16_t address = uint16_t(((cmd[1] << 8) | cmd[2]) & 0xFFE0);

                if (has_pak && address < kPakSize) {
                    pak_write_block(port, address, &cmd[3]);
                }

                resp[0] = has_pak ? pak_data_crc(&cmd[3]) : uint8_t(~pak_data_crc(&cmd[3]));
                break;
            }

            default:
                *rx_byte |= 0x80;
                break;
        }
    }

    // Walks the PIF command blocks: per port [tx length][rx length][tx bytes][rx bytes]; 0 skips a
    // port, 0xFF is padding and 0xFE ends the list.
    void run_pif_commands()
    {
        int port = 0;
        size_t i = 0;

        while (i < 63 && port < 4) {
            const uint8_t tx = g_pif_ram[i];

            if (tx == 0xFE) {
                break;
            }

            if (tx == 0xFF || tx == 0xFD) {
                i++;
                continue;
            }

            if (tx == 0) {
                port++;
                i++;
                continue;
            }

            if (i + 1 >= 63) {
                break;
            }

            const size_t tx_len = tx & 0x3F;
            const size_t rx_len = g_pif_ram[i + 1] & 0x3F;
            const size_t cmd = i + 2;
            const size_t resp = cmd + tx_len;

            if (resp + rx_len > 63) {
                break;
            }

            run_pif_command(port, &g_pif_ram[i + 1], &g_pif_ram[cmd], &g_pif_ram[resp]);

            i = resp + rx_len;
            port++;
        }
    }
}

// The game's osContInit runs in the runtime, which never sets the game's own libultra globals, so
// set them the way osContInit would: last command = reset, and four ports to query.
extern "C" void xg2_osContInit(uint8_t* rdram, recomp_context* ctx)
{
    osContInit_recomp(rdram, ctx);

    rdram[(0x8018AD68u & 0x1FFFFFFF) ^ 3] = 0xFF;
    rdram[(0x8018AD69u & 0x1FFFFFFF) ^ 3] = 4;
}

// __osSiRawStartDma (func_80087C78): a0 = direction (1 writes the PIF RAM, 0 reads it back), a1 =
// the 64-byte buffer in RDRAM. A write runs the commands at once; the read returns the responses.
extern "C" void xg2_si_rawdma(uint8_t* rdram, recomp_context* ctx)
{
    const uint32_t dir = (uint32_t)ctx->r4;
    const uint32_t buf = (uint32_t)ctx->r5 & 0x1FFFFFFF;

    for (uint32_t i = 0; i < 64; i++) {
        if (dir == 1) {
            g_pif_ram[i] = rdram[(buf + i) ^ 3];
        }
        else {
            rdram[(buf + i) ^ 3] = g_pif_ram[i];
        }
    }

    if (dir == 1) {
        run_pif_commands();
    }

    ultramodern::send_si_message();
    ctx->r2 = 0;
}

// The cartridge keeps the game's code LZSS-compressed. On hardware the IPL3 copies ROM 0x1000 onward to
// 0x8004B400 and main() (0x8004B498) unpacks the block at ROM 0x1620 over 0x8004BA20. The recompiled
// code starts at 0x8004BA20, so the host does that unpacking here. The overlays above 0x80096540 are
// LHUF-decoded by the game itself (xg2_lhuf_decode).
namespace {
    constexpr uint32_t kBootRom = 0x1000;
    constexpr uint32_t kCodeBlockRom = 0x1620;
    constexpr uint32_t kBootVram = 0x8004B400u;
    constexpr uint32_t kCodeVram = 0x8004BA20u;
    constexpr uint32_t kLzssMagic = 0x4C5A5353u;

    uint32_t read_be32(std::span<const uint8_t> data, size_t off) {
        return (uint32_t(data[off]) << 24) | (uint32_t(data[off + 1]) << 16) | (uint32_t(data[off + 2]) << 8) | uint32_t(data[off + 3]);
    }

    // tools/lzss.py: flag byte LSB first, 1 = literal, 0 = 12-bit ring offset + 4-bit length (+3).
    std::vector<uint8_t> lzss_decompress(std::span<const uint8_t> comp, size_t out_size) {
        std::vector<uint8_t> out;
        out.reserve(out_size);
        uint8_t ring[4096] = {};
        uint32_t r = 0xFEE;
        size_t src = 0;
        uint32_t flags = 0;
        int nbits = 0;

        while (out.size() < out_size && src < comp.size()) {
            if (nbits == 0) {
                flags = comp[src++];
                nbits = 8;
            }

            const bool literal = (flags & 1) != 0;
            flags >>= 1;
            nbits--;

            if (literal) {
                if (src >= comp.size()) {
                    break;
                }
                const uint8_t b = comp[src++];
                out.push_back(b);
                ring[r] = b;
                r = (r + 1) & 0xFFF;
                continue;
            }

            if (src + 1 >= comp.size()) {
                break;
            }
            const uint32_t b1 = comp[src];
            const uint32_t b2 = comp[src + 1];
            src += 2;
            const uint32_t offset = b1 | ((b2 & 0xF0) << 4);
            const uint32_t length = (b2 & 0x0F) + 3;
            for (uint32_t k = 0; k < length && out.size() < out_size; k++) {
                const uint8_t b = ring[(offset + k) & 0xFFF];
                out.push_back(b);
                ring[r] = b;
                r = (r + 1) & 0xFFF;
            }
        }
        return out;
    }

    // RDRAM holds each 32-bit word in host order, so byte i of an N64 address lives at (i ^ 3).
    void copy_to_rdram(uint8_t* rdram, uint32_t vram, std::span<const uint8_t> bytes) {
        const size_t base = vram - 0x80000000u;
        for (size_t i = 0; i < bytes.size(); i++) {
            rdram[(base + i) ^ 3] = bytes[i];
        }
    }

    void map_kseg1(uint8_t* rdram) {
        // The recompiled libultra still pokes hardware registers through KSEG1 (0xA4xxxxxx, 0xBFC0xxxx),
        // which is rdram + 0x20000000.., outside the memory librecomp commits. Map it so those reads return 0.
#ifdef _WIN32
        DWORD old = 0;
        const bool ok = VirtualProtect(rdram + 0x20000000ull, 0x20000000ull, PAGE_READWRITE, &old) != 0;
#else
        const bool ok = mprotect(rdram + 0x20000000ull, 0x20000000ull, PROT_READ | PROT_WRITE) == 0;
#endif
        if (!ok) {
            fprintf(stderr, "[xg2] could not map the KSEG1 range; hardware register reads will fault\n");
        }
    }
}

extern "C" void xg2_register_functions();

extern "C" void xg2_on_init(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    g_rdram = rdram;
    map_kseg1(rdram);

    std::span<const uint8_t> rom = recomp::get_rom();
    if (rom.size() < kCodeBlockRom + 0x18 || read_be32(rom, kCodeBlockRom + 0xC) != kLzssMagic) {
        fprintf(stderr, "[xg2] the ROM has no LZSS code block at 0x%X\n", kCodeBlockRom);
        return;
    }

    copy_to_rdram(rdram, kBootVram, rom.subspan(kBootRom, kCodeBlockRom - kBootRom));

    const uint32_t header_size = read_be32(rom, kCodeBlockRom + 0x8);
    const uint32_t decompressed_size = read_be32(rom, kCodeBlockRom + 0x10);
    const uint32_t compressed_size = read_be32(rom, kCodeBlockRom + 0x14);
    const size_t start = kCodeBlockRom + header_size;
    const size_t available = rom.size() > start ? rom.size() - start : 0;
    std::vector<uint8_t> code = lzss_decompress(rom.subspan(start, std::min<size_t>(compressed_size, available)), decompressed_size);

    copy_to_rdram(rdram, kCodeVram, code);
    printf("[xg2] unpacked 0x%zX bytes of code to 0x%08X (expected 0x%X)\n", code.size(), kCodeVram, decompressed_size);

    // librecomp's load_overlays only maps sections the game DMAs in. The code is unpacked here instead,
    // so register every recompiled function for indirect calls.
    xg2_register_functions();
    fflush(stdout);
}


// the entrypoint thread: replicate boot stub (func_8004BA20 was ignored)
extern "C" void xg2_entrypoint(uint8_t* rdram, recomp_context* ctx) {
    printf(">>> XG2 GAME THREAD STARTED <<<\n"); fflush(stdout);
    // Replicate the boot stub (func_8004BA20): set the stack pointer. The .bss
    // it zeroes is already zero in our fresh RDRAM. sp must be sign-extended
    // (the MEM_* macros are 0xFFFFFFFF80000000-based).
    ctx->r29 = (gpr)(int64_t)(int32_t)0x803FFFF0;  // sp = 0x803FFFF0
    func_8004E094(rdram, ctx);
    printf(">>> game init returned <<<\n"); fflush(stdout);
}

// The Windows build armed guard-page write watches here for debugging. They are not ported.
extern "C" void xg2_arm_watch() {}
extern "C" void xg2_watch_enable() {}

// ============================================================================
// XG2_FLYCAM (=1) -- Host-controlled free-fly debug camera (N64 recomp).
//
// Override the chase camera with WASD + RMB-look + E/Q up/down, Shift boost, R reset.
// Lives in the host (not a recompiled game function): reads keyboard/mouse, holds
// eye/tgt/up in host memory, and on every func_80097F10 entry (camera dispatcher)
// writes them into the game's GLOBAL chase camera struct at 0x80090EA0
// (eye@+0x0, tgt@+0xc, up@+0x18, eye-vel@+0x24).
//
// Why this exists: when the recomp's chase camera goes NaN the race renders black
// (geometry+textures are present in the framebuffer, but the view-matrix is
// degenerate). With the fly-cam ON, the chase is bypassed and the user can fly
// anywhere in the scene to confirm geometry/textures are present independent
// of the chase-cam NaN bug. Force-racer's per-bike and camfix's global camera
// writes both early-out when flycam is active so the user's pose sticks.
//
// Inputs:  WASD move (forward/back/left/right in eye-relative frame)
//          E/Q   climb / descend
//          RMB   hold + move mouse to look (yaw/pitch, pitch clamped +-86 deg)
//          Shift 5x speed boost
//          R     reset to default vantage (above the parked bike, looking at it)
//          K     reorient only -- yaw/pitch -> 0, no teleport
//
// World units are RAW N64 game units (the same space as the recomp'd tracker;
// bike parked pose ~6887,1184,6452). Movement step matches the dispatcher
// rate (~30 Hz): 23.3 units walking, 150 units sprinting -- ~700 / 4500 u/s.
// ============================================================================
struct FlycamHostState {
    bool init = false;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float yaw = 0.0f, pitch = 0.0f;
    XG2Point last_mouse{0, 0};
    bool last_rmb = false;
    uint32_t last_frame = 0;
};
static FlycamHostState g_flycam_host;

extern "C" void xg2_flycam(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    if (getenv("XG2_FLYCAM") == nullptr) return;

    // one-time init: seed the host pose from the live racer so we start
    // somewhere interesting (above the parked bike), not empty space.
    if (!g_flycam_host.init) {
        uint32_t bike = 0x80170880u;
        float bx = *(float*)(rdram + (bike & 0x1FFFFFFF));
        float by = *(float*)(rdram + ((bike + 4) & 0x1FFFFFFF));
        float bz = *(float*)(rdram + ((bike + 8) & 0x1FFFFFFF));
        if (bx == bx && by == by && bz == bz && (bx > 1000.0f || bx < -1000.0f)) {
            g_flycam_host.x = bx + 600.0f;
            g_flycam_host.y = by + 350.0f;
            g_flycam_host.z = bz + 600.0f;
        } else {
            g_flycam_host.x = 5500.0f; g_flycam_host.y = 2500.0f; g_flycam_host.z = 7000.0f;
        }
        xg2_cursor_pos(&g_flycam_host.last_mouse);
        g_flycam_host.init = true;
        static int once = 0;
        if (once++ < 1) {
            printf("[flycam] ON -- WASD move / RMB mouselook / E-Q climb / Shift boost / R reset / K reorient\n");
            fflush(stdout);
        }
    }

    // resolve RMB + cursor each call
    bool rmb_now = (xg2_key_state(XG2_VK_RBUTTON) & 0x8000) != 0;
    XG2Point mouse_now; xg2_cursor_pos(&mouse_now);
    if (rmb_now && !g_flycam_host.last_rmb) g_flycam_host.last_mouse = mouse_now;
    g_flycam_host.last_rmb = rmb_now;

    // integrate input ONCE per game-frame (camera dispatcher fires per game tick).
    uint32_t frame = *(uint32_t*)(rdram + ((0x80173D08u) & 0x1FFFFFFF));
    // mouse-look applies on every call while RMB is held -- per-frame-gating this
    // would freeze yaw/pitch the moment the game halts (race-init crash, pause).
    if (rmb_now) {
        float dx = (float)(mouse_now.x - g_flycam_host.last_mouse.x);
        float dy = (float)(mouse_now.y - g_flycam_host.last_mouse.y);
        constexpr float kSens = 0.0045f;             // rad per pixel
        g_flycam_host.yaw   -= dx * kSens;
        g_flycam_host.pitch -= dy * kSens;
        if (g_flycam_host.pitch >  1.5f) g_flycam_host.pitch =  1.5f;
        if (g_flycam_host.pitch < -1.5f) g_flycam_host.pitch = -1.5f;
        g_flycam_host.last_mouse = mouse_now;
    }
    if (frame != g_flycam_host.last_frame) {
        g_flycam_host.last_frame = frame;
        if (xg2_key_state('R') & 0x8000) {
            uint32_t bike = 0x80170880u;
            float bx = *(float*)(rdram + (bike & 0x1FFFFFFF));
            float by = *(float*)(rdram + ((bike + 4) & 0x1FFFFFFF));
            float bz = *(float*)(rdram + ((bike + 8) & 0x1FFFFFFF));
            g_flycam_host.x = bx + 600.0f; g_flycam_host.y = by + 350.0f; g_flycam_host.z = bz + 600.0f;
            g_flycam_host.yaw = g_flycam_host.pitch = 0.0f;
        }
        if (xg2_key_state('K') & 0x8000) { g_flycam_host.yaw = g_flycam_host.pitch = 0.0f; }
        constexpr float step = 23.3f;
        constexpr float sstep = 150.0f;
        bool shift = (xg2_key_state(XG2_VK_SHIFT) & 0x8000) != 0;
        float stepNow = shift ? sstep : step;
        float cy = cosf(g_flycam_host.yaw),   sy = sinf(g_flycam_host.yaw);
        float cp = cosf(g_flycam_host.pitch), sp = sinf(g_flycam_host.pitch);
        float fx = sy * cp, fy = sp, fz = cy * cp;       // forward
        float rx = cy,           rz = -sy;               // right (yaw-only, no upward tilt)
        if (xg2_key_state('W') & 0x8000) { g_flycam_host.x += fx * stepNow; g_flycam_host.y += fy * stepNow; g_flycam_host.z += fz * stepNow; }
        if (xg2_key_state('S') & 0x8000) { g_flycam_host.x -= fx * stepNow; g_flycam_host.y -= fy * stepNow; g_flycam_host.z -= fz * stepNow; }
        if (xg2_key_state('D') & 0x8000) { g_flycam_host.x += rx * stepNow; g_flycam_host.z += rz * stepNow; }
        if (xg2_key_state('A') & 0x8000) { g_flycam_host.x -= rx * stepNow; g_flycam_host.z -= rz * stepNow; }
        if (xg2_key_state('E') & 0x8000) { g_flycam_host.y += stepNow; }
        if (xg2_key_state('Q') & 0x8000) { g_flycam_host.y -= stepNow; }
    }
    if (!rmb_now) g_flycam_host.last_mouse = mouse_now;

    // write the GLOBAL chase-camera struct: eye, tgt, up, eye-vel.
    constexpr float FLY_FAR = 2000.0f;        // raw units look-ahead (FAR collides with a windows.h macro)
    float cy2 = cosf(g_flycam_host.yaw), sy2 = sinf(g_flycam_host.yaw);
    float cp2 = cosf(g_flycam_host.pitch), sp2 = sinf(g_flycam_host.pitch);
    float txh = g_flycam_host.x + sy2 * cp2 * FLY_FAR;
    float tyh = g_flycam_host.y + sp2 * FLY_FAR;
    float tzh = g_flycam_host.z + cy2 * cp2 * FLY_FAR;
    const uint32_t CAMP = 0x80090EA0u;
    float* cam = (float*)(rdram + (CAMP & 0x1FFFFFFF));
    cam[0] = g_flycam_host.x;  cam[1] = g_flycam_host.y;  cam[2] = g_flycam_host.z;
    cam[3] = txh;              cam[4] = tyh;              cam[5] = tzh;
    cam[6] = 0.0f;             cam[7] = 1.0f;             cam[8] = 0.0f;
    for (int i = 9; i < 12; i++) cam[i] = 0.0f;            // zero eye-vel (kill spring)
    // Q3 fix: force mode=0 (chase) so the body uses the look-at math with our eye/tgt/up
    // instead of a stale mode (intros/replay/finish paths) that would ignore our pose.
    cam[0x1DC / 4] = 0.0f;
}
