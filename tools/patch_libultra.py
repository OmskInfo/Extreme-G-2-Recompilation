#!/usr/bin/env python3
# Forward-patch recompiled libultra entry points in boot_code.c to librecomp's native
# os*_recomp implementations (so the game uses real DMA/input/video instead of the raw-MIPS
# hardware-poking recompiled bodies). Always patches from boot_code.c.orig -> boot_code.c so
# it's idempotent and re-appliable after any N64Recomp re-run.
#
# Mapping is built incrementally as libultra functions are identified (addr -> os* name).
import os, re, shutil, sys

SRC = 'RecompOutput/boot_code.c'
ORIG = SRC + '.orig'

# func_XXXX (game's recompiled libultra entry) -> librecomp os*_recomp implementation.
MAP = {
    # Identified by observed call args (reliable). Route to librecomp's ultramodern bridges so the
    # game's threads run on the real host scheduler.
    'func_8007D0E8': 'osStartThread_recomp',   # osStartThread(thread) [recompiled in boot_code.c]
    'func_80086DD8': 'osCreateViManager_recomp', # creates VI mgr thread + retrace event queue (touches 0xA440)
    # 0x800952B0 = __osRunningThread (scheduler global). These read/write it -> THREAD funcs, not VI:
    'func_80087138': 'osGetThreadPri_recomp',   # returns (t?t:__osRunningThread)->priority(+4)
    'func_8007D008': 'osSetThreadPri_recomp',   # sets thread->priority(+4) + re-queues/reschedules
    'func_8007BCD8': 'osCreateMesgQueue_recomp', # the game's version links both thread lists to __osThreadTail (0x800952A0), which ultramodern reads as a queued thread
    'func_8007CD08': 'xg2_osRecvMesg',          # osRecvMesg + log race-init/id4 callers (find the block)
    # func_8007CE48 = osSendMesg; handled via a guarded PREPEND below (NULL-queue check) that still
    # forwards to osSendMesg_recomp, so it is intentionally NOT in MAP.
    'func_8007C848': 'osStopThread_recomp',     # (t?t:__osRunningThread) set STOPPED + dequeue
    'func_8007CF98': 'osSetEventMesg_recomp',   # __osEventStateTab[event*8]=mq,msg (PI/SI/VI/SP/DP)
    'func_800872A8': 'osViSetEvent_recomp',     # registers VI retrace queue (writes 0x80095644)
    # VI mode/framebuffer: feed ultramodern's VI state so RT64 knows the scanout framebuffer + mode.
    # Identified by disasm: both touch __osViNext (global @0x80095644). osViSwapBuffer stores a0 to
    # __osViNext->framep(+0x8); osViSetMode stores a0 to __osViNext->modep(+0x4). Without these,
    # update_vi() leaves all VI regs 0 -> RT64 has no framebuffer -> black screen.
    # OSViContext: +0x4=framep, +0x8=modep. func_800876D8 writes +0x4 (=framebuffer; its args
    # 0x400/0x25C00 ARE the DL render targets), func_80087318 writes +0x8 (=mode). (Had these swapped.)
    'func_800876D8': 'osViSwapBuffer_recomp',   # osViSwapBuffer(fb) -> __osViNext->framep (+0x4)
    'func_80087318': 'osViSetMode_recomp',      # osViSetMode(mode) -> __osViNext->modep (+0x8)
    # --- controller (SI) subsystem: unblocks the game thread (was waiting on SI-done event) ---
    # Identified by reading bodies (SI hardware regs 0xA4800000/04/10 in __osSiRawStartDma=func_80087C78):
    'func_80088048': 'xg2_osContInit',              # (mq,bitpattern,data); osContInit_recomp, then the game's own __osContLastCmd/__osMaxControllers
    'func_80087DE8': 'osContStartReadData_recomp',  # (mq); __osSiGetAccess, pack, RawStartDma WRITE/READ -> fires SI
    'func_80087EAC': 'osContGetReadData_recomp',    # (OSContPad*); unpacks PIF ram -> button/stick_x/stick_y/errno
    # --- RSP task submission (graphics/audio): unblocks the frame, drives RT64 rendering ---
    # Identified by SP hardware regs (SP_MEM/DRAM/RD_LEN 0xA404000x, SP_PC 0xA4080000, SP_STATUS 0xA4040010):
    'func_80086A44': 'osSpTaskLoad_recomp',          # (OSTask*); 4x raw SP DMA (load ucode+data) -> no-op in librecomp
    'func_80086BD4': 'osSpTaskStartGo_recomp',       # (OSTask*); wait-not-busy + SP GO -> ultramodern::submit_rsp_task
    # --- PI/asset DMA (option C): replace ONLY the hardware leaf __osEPiRawStartDma (the single
    # choke point the PI manager calls). Custom bridge does the ROM->RDRAM transfer + posts the PI
    # event so the manager's normal flow completes for ALL DMAs. ABI: a0=dir,a1=devAddr,a2=dram,a3=size.
    # (func_8008E518=osEPiStartDma now runs UNCHANGED as recompiled code -> enqueues to the manager.)
    'func_800866E8': 'osAiSetFrequency_recomp',     # reads __osViClock (0x80095288), divides by the rate
    'func_80086848': 'osAiSetNextBuffer_recomp',    # AI_DRAM_ADDR/AI_LEN (0xA4500000/04), 8K-boundary hardware bug workaround
    'func_8008D0A8': 'xg2_pi_rawdma',                # __osEPiRawStartDma -> app/main.cpp PI bridge
    # NOTE: func_80087C78 (__osSiRawStartDma) is an IGNORED stub -> routed in runtest/stubs.c instead.
    # NOTE: osCreateThread (func_8007BD08) is a STUB in stubs.c, routed there (not here).
    # CAUTION: inference is unreliable -- func_8007C9E8 looked like osContInit but isn't.
    # --- to add as identified ---
    # PI (assets):  osCartRomInit_recomp, osCreatePiManager_recomp, osEPiStartDma_recomp
    # VI:           osViSwapBuffer_recomp, osViSetMode_recomp, ...
    # AI:           osAiSetFrequency_recomp, osAiSetNextBuffer_recomp
    # SP/DP:        osSpTaskLoad_recomp, ...
}

# INSTRUMENT: prepend a trace log (keeps the original body) to OBSERVE a function's args at
# runtime -> reliable identification (vs guessing). func_XXXX -> short label.
INSTRUMENT = {
    'func_8004E21C': 'GAME_THREAD',   # game thread entry
    'func_8005566C': 'MAINLOOP',      # reached the per-frame loop?
    'func_8005C0BC': 'GFXINIT',       # graphics/scheduler init (creates 0x8017EFC8, submits init task)
    'func_8006C128': 'RENDER',        # RSP render-submit path (calls osSpTaskStartGo)
    'func_8007D8CC': 'B1RELOC',       # B1 file relocation (a0=buffer w/ loaded B1 file; dump header)
    'func_80097040': 'INIT97040',     # allocates the 0x8018D328 callback-manager (race-path crash root)
    'func_80052F5C': 'FN52F5C',       # caller of both INIT97040 and the crashing iterator func_80097430
    'func_8004D3A8': 'HEAPINIT',      # InitHeap(base@a0,size@a1) -> D_80090D00/D04; must run before mallocs
    'func_80053F00': 'SERVER',        # the game/gfx server thread loop that dispatches per-screen render (func_8006D1EC)
    'func_8006D1EC': 'RENDERFN',      # the per-screen render fn (calls func_8006C128 = DL build) — does it run?
    'func_8012A290': 'RACERSETUP',    # id4-thread cmd 0x14/0x16 handler body (per-racer setup) — is it received?
    'func_800541C0': 'ID4THREAD',     # the id4 game-logic/render thread entry — confirm it runs
    # race-init (func_80052F5C) sub-calls — find the LAST one entered = where race-init blocks/crashes.
    # (func_800521BC now uses a PREPEND trackwatch instead of this INSTRUMENT tag)
    'func_800503F8': 'RI_503F8',
    'func_800AC1E8': 'RI_AC1E8',
    'func_800A6C30': 'RI_A6C30',
    'func_800600D8': 'ID5_RENDER',
    'func_800B0F10': 'HUD_ASSET_INIT',
    'func_800B1558': 'HUD_ASSET_SETUP',
    'func_8010AAC8': 'HUD_LAYOUT_INIT',
    'func_8005F6B8': 'ID5_F6B8',
    'func_8005F980': 'ID5_F980',
    'func_80072E00': 'ID5_72E00',
    'func_800A9AE8': 'RI_A9AE8',
    'func_800C9704': 'XCONTEST',   # Extreme Contest submenu (item0=0xC path) — does it run + fill the config?
}
# APPEND: inject raw C right before the function's closing brace (body kept). Restores MIPS
# fall-throughs that N64Recomp drops: when the symbol map splits one real function into two entry
# points, execution on hardware falls off the first label into the second, but the recompiled first
# function silently returns instead. Audit tool: tools/audit_fallthrough.py (scans the pristine
# boot_code.c.orig for reachable fall-off-the-end function tails).
APPEND = {
    # [ambient-fix / "party lights"] func_800F1B64's else path (track mesh-lighting present, i.e.
    # every race) computes the bike's current lit-triangle pointer into $a2/ctx->r6 and CONTINUES in
    # func_800F1BFC, which writes the bike's Lights7 AMBIENT from the triangle's animated lit color
    # (this is how the bike picks up the start-tunnel light show, and how it stops once outside).
    # With the fall-through dropped, ambient was never written in-race: buffer0 kept the menu-time
    # grey 0x808080, buffer1 stayed black 0x000000, and the per-frame double-buffer toggle flashed
    # the bike grey<->black for the whole race. Only the else path reaches the function end (the
    # no-mesh grey path returns explicitly above), so chaining here is exactly the hardware behavior.
    'func_800F1B64': 'func_800F1BFC(rdram, ctx); return;',
    # same defect, same fix (found by the audit; not yet tied to a visible symptom):
    'func_800BE064': 'func_800BE068(rdram, ctx); return;',
    'func_801067F4': 'func_80106C10(rdram, ctx); return;',
}
# PREPEND: inject raw C right after the function's opening brace (body kept). For surgical fixups
# the recomp can't express. func_XXXX -> C code string.
PREPEND = {

    # The audio frame (func_8005C538) reads AI_LEN (0xA4500004) through KSEG1 instead of osAiGetLength.
    # Mirror the runtime's queued byte count there so it sizes each audio frame from the real backlog.
    'func_8005C538': 'xg2_ai_len_mirror(rdram, ctx);',

    # Lazy main-heap init: the game never sets up its heap early (skipped boot loader) so osMalloc
    # (func_8004D4A8) sees base D_80090D00==0 and fails every allocation. Use the EXACT values the
    # real InitHeap (func_8004D3A8, called at 0x80053338) passes: base 0x800B55C0, size 0x31880 (the
    # former boot/overlay region, repurposed as heap; BSS pools like the render free-list at 0x80449xxx
    # live ABOVE it). The earlier guess 0x80400000/0x380000 overlapped BSS -> the 0xD000 track-mesh
    # copy clobbered the live render-allocator pool at 0x80449DD8/DF4 -> list-unlink crash (wall #3 p2).
    # (No heap PREPEND: the game sets up its own heaps -- CF8 via func_8004D358 (from func_8004E094)
    # for boot/menu, and the primary heap via func_80052F5C's InitHeap(0x800B55C0,0x31880) for the
    # race. Manually poking the heap globals fought that and corrupted BSS. See app/main.cpp xg2_on_init.)
    # LHUF (func_8005B224): the game re-decompresses code blocks A/B/C at runtime from a compressed
    # source we never staged (we inject DECOMPRESSED code) -> garbage overwrites correct code/data.
    # Skip the exact code-block calls (dst+size); our injected image already holds the decompressed
    # code. (Asset decompression from ROM offsets is a separate, deeper unsolved issue -- see memory.)
    # Skip decompresses whose DEST is a REPURPOSED region: 0x800B55C0 (overlay#2 -> primary heap via
    # InitHeap) and 0x800E6E40 (overlay#3 -> the HANDLE-MANAGER memory pool set by func_80063650,
    # dword_801823DC=&0x800E6E40 size 0x85388). Decompressing into these clobbers the heap / handle
    # pool (poolHead[0..3] seen zeroed -> handle alloc returns garbage -> crash). 0x80096540 (overlay#1)
    # kept skipped too (the injected image already holds it). This pairs with letting the game manage
    # its own heaps (real-boot path) -- those regions must stay as heap/pool, not be re-decompressed.
    # WALL #3 p6 FIX: the recompiled LHUF decoder produces garbage (verified). Skip the overlay
    # repurpose-regions as before, then REPLACE the decode with our correct C port (xg2_lhuf_decode),
    # which reads the compressed source straight from ROM (or RDRAM) and writes the decoded bytes to
    # dest via MEM_B. Return the decompressed size in v0 like the original.
    # Skip decision moved to xg2_lhuf_gate (app/main.cpp): same three overlay-repurpose triples, but
    # 0x800E6E40/0x85388 (overlay#3 = race PHYSICS code+rodata) is allowed through when XG2_ALLOW_OVL3
    # is set -- the black-race root cause is that skipping it leaves menu string-table data where the
    # race's collision constants (T_FLT_800E6F98 etc.) must be. The gate logs every skip/allow.
    'func_8005B224': ('{xg2_dbg_lhuf(rdram,ctx); if (xg2_lhuf_gate(rdram,ctx)) return;'
                      'uint32_t s=(uint32_t)ctx->r4,d=(uint32_t)ctx->r5,sz=(uint32_t)ctx->r6;'
                      'xg2_lhuf_decode(rdram,s,d,sz);ctx->r2=(gpr)(int32_t)sz;return;}'),
    # [recover-build 2026-07-09] # GUARDED lazy main-heap init (wall #3 fix): the race-init dispatcher func_80052F5C takes a
    # [recover-build 2026-07-09] # "resume" path that SKIPS its InitHeap(0x800B55C0,0x31880) at 0x80053338 (verified: HEAPINIT
    # [recover-build 2026-07-09] # never traces), expecting a prior full-init our boot path never ran. So D_80090D00/D04 stay 0,
    # [recover-build 2026-07-09] # the very first osMalloc (this fn) for the 0x24 callback-mgr (func_80097040) returns NULL, and
    # [recover-build 2026-07-09] # func_80097430 derefs the NULL head (+8) -> crash. Fix: if the primary heap is STILL virgin
    # [recover-build 2026-07-09] # (D00==0 && D04==0) at point-of-use, init it to the EXACT values the game's InitHeap would.
    # [recover-build 2026-07-09] # WALL #3 part 4 FIX (2026-06-24): ALSO require CF8(D_80090CF8)==0. When D00==0 the allocator
    # [recover-build 2026-07-09] # is SUPPOSED to fall back to the CF8 pool (func_8004D434). func_8005F980 does
    # [recover-build 2026-07-09] # func_8004D420(reset D00/D04=0) -> func_8004D358(set CF8=0x801A3000) -> func_80063650(handle
    # [recover-build 2026-07-09] # table alloc) -> the table should land in CF8, NOT 0x800B55C0. Firing the lazy init there
    # [recover-build 2026-07-09] # forced the table to 0x800B55C0, which ALIASED an epoch-1 scheduler node (allocated at the same
    # [recover-build 2026-07-09] # base before the heap reset) -> func_80082900 dispatched that node, [node+8] = stale handle data
    # [recover-build 2026-07-09] # = 0x800E6E40 -> "Failed to find function". So only rescue when CF8 is ALSO dead (the genuine
    # [recover-build 2026-07-09] # part-3 case where func_8004D358 hasn't run yet -> fallback would return 0/NULL).
    # [recover-build 2026-07-09] # (rdram+0x90D00 = N64 0x80090D00 = D00; 0x90CF8 = CF8; words native-order, plain u32 ok.)
    'func_8004D4A8': ('{uint32_t* hp=(uint32_t*)(rdram+0x90D00u);'
                      'uint32_t cf8=*(uint32_t*)(rdram+0x90CF8u);'
                      'if(hp[0]==0u&&hp[1]==0u&&cf8==0u){hp[0]=0x800B55C0u;hp[1]=0x31880u;'
                      'xg2_dbg_heapinit((uint32_t)ctx->r4);} xg2_dbg_d4a8(rdram,ctx);}'),
    # LZSS decompressor (dispatched by func_80063A3C on the 'LZSS' magic): takes the compressed
    # source in a0 (r4) like LHUF, so the same ROM-staging fix applies. (COPY/func_8005AB80 is NOT
    # staged -- it handles its own source/streaming and staging corrupts it.)
    # WALL #3 p7 FIX: do NOT stage LZSS. The decompressor's buffered reader (func_8005A978) DMAs the
    # source via osEPiStartDma (func_8008E518) treating it as a CARTRIDGE address. func_8005AC70 is
    # called with a RAW ROM offset (e.g. 0x00B511E8) which the PI bridge (xg2_pi_rawdma) reads
    # correctly. Staging repointed r4 to scratch 0x80800000 (RDRAM) -> the DMA then read ROM[0x800000]
    # -> garbage/zeros (the B1 bundle decoded to all-zeros). Staging was a pre-PI-bridge workaround;
    # now it's harmful. Just observe with the diag and let the reader DMA from ROM.
    'func_8005AC70': 'xg2_dbg_lzss(rdram,ctx);',  # LZSS decompressor (magic 'LZSS') — reader DMAs from ROM
    # [recover-build 2026-07-09] # (reverted experiments: func_8005C538 force-render, func_8004F31C NULL-guard, func_80087EAC input-
    # [recover-build 2026-07-09] # inject. The render thread crashes on garbage race-scene data before render; none unblocked pixels.)
    # [recover-build 2026-07-09] # WALL #3 p7 NOTE: do NOT stage func_8005AB80 globally — it has a streaming/DMA mode and blanket
    # [recover-build 2026-07-09] # staging crashes its normal uses (confirmed). The B1 bundle header read needs a targeted fix.
    # [recover-build 2026-07-09] # diag: catch the garbage-size memcpy (corrupted asset descriptor) at race entry
    # [recover-build 2026-07-09] 'func_800619B0': ('{uint32_t dd=(uint32_t)ctx->r4,sz=(uint32_t)ctx->r6;'
                      # [recover-build 2026-07-09] 'if(sz>0x800000u||(dd>=0x80440000u&&dd<0x80450000u)||(dd<0x80372000u&&dd+sz>0x80360000u))'
                      # [recover-build 2026-07-09] 'xg2_dbg_badcopy(dd,(uint32_t)ctx->r5,sz);}'),
    # [recover-build 2026-07-09] 'func_8007DA18': 'xg2_dbg_listins(rdram,ctx);',   # diag: catch the garbage-next list node
    # [recover-build 2026-07-09] 'func_8007E734': 'xg2_dbg_e734(rdram,ctx);',      # diag: dump the list container w/ corrupt head
    # [recover-build 2026-07-09] # diag wall#3 p4: walk the D_800952D0 callback/timer list; the crash is func_80082900 dispatching
    # [recover-build 2026-07-09] # a node whose handler(+8)==0x800E6E40 (handle-pool base). Dump nodes to find the corrupt one.
    # [recover-build 2026-07-09] 'func_80082900': 'xg2_dbg_cblist(rdram,ctx);',
    # [recover-build 2026-07-09] # diag wall#3 p4: catch the bad node being inserted into the scheduler list (func_80086088).
    # [recover-build 2026-07-09] 'func_80086088': 'xg2_dbg_cbinsert(rdram,ctx);',
    # [recover-build 2026-07-09] # diag wall#3 p5: catch bad handle->pointer resolves (func_800639B0) feeding func_8009DC54.
    # [recover-build 2026-07-09] 'func_800639B0': 'xg2_dbg_hresolve(rdram,ctx);',
    # [recover-build 2026-07-09] # diag wall#3 p5: count handle allocs (func_80063730) + handle-mgr inits (func_80063650) to
    # [recover-build 2026-07-09] # find the handle leak that exhausts the 63-entry table (freeHandle->0).
    # [recover-build 2026-07-09] # WALL #3 p5 +0x20 alloc pad (RESTORED 2026-07-07 after a failed removal): the game's LZSS
    # [recover-build 2026-07-09] # decompressor overshoots exact-fit pool blocks and clobbers the next free-block header; the pad
    # [recover-build 2026-07-09] # absorbs it. Removal experiment: pool layout matched real HW (poolHead 0x800EC400) but the
    # [recover-build 2026-07-09] # race-scene allocations at GO then read garbage free-list headers after the overlay#3 race-load
    # [recover-build 2026-07-09] # decode -> scene objects never built -> EMPTY race DLs (zeros -> NOP-runaway, caught by the
    # [recover-build 2026-07-09] # rt64-guard) -> race never started. With the pad the race demonstrably plays. Revisit only with
    # [recover-build 2026-07-09] # a real understanding of how the game reconciles pool state across the race-load decode.
    'func_80063730': '{ctx->r4=(gpr)(int32_t)((uint32_t)ctx->r4+0x20u);} xg2_dbg_halloc(rdram,ctx);',
    # [recover-build 2026-07-09] 'func_80063650': 'xg2_dbg_hinit(rdram,ctx);',
    # [recover-build 2026-07-09] # diag wall#3 p5: func_8009DC54 zeroes a fixed 0x9C0 bytes; catch it overrunning a small pool block.
    # [recover-build 2026-07-09] 'func_8009DC54': 'xg2_dbg_dc54(rdram,ctx);',
    # [recover-build 2026-07-09] # diag wall#3 p6: string-table lookup returning a garbage wide-string pointer.
    # [recover-build 2026-07-09] 'func_80061894': 'xg2_dbg_strtab(rdram,ctx);',
    # [recover-build 2026-07-09] # diag wall#3 p7: B1 asset-bundle loader — check if its ROM source >8MB reads a garbage header.
    # [recover-build 2026-07-09] 'func_800AB970': 'xg2_dbg_b1bundle(rdram,ctx);',
    # [recover-build 2026-07-09] 'func_800ABD7C': 'xg2_dbg_b1asset(rdram,ctx);',
    # [recover-build 2026-07-09] # observe the render-gate registers s2/s3 (caller func_8005566C's, via shared ctx).
    # [recover-build 2026-07-09] 'func_8006CF98': 'xg2_dbg_s2s3(rdram,ctx);',
    # [recover-build 2026-07-09] # WALL #3 (render reached): guard the race-init scene-graph reachability mark-walk. It indexes
    # [recover-build 2026-07-09] # records[array[node]*12] where array[node] is sometimes a garbage child index (asset relocated/
    # [recover-build 2026-07-09] # walked before its async load completes) -> wild deref -> intermittent crash that kills the
    # [recover-build 2026-07-09] # process before the attract-demo race. xg2_f31c_guard replicates the three loads and returns 1
    # [recover-build 2026-07-09] # if any would land outside RDRAM, so we skip that (sub)node instead of crashing. Keeps the body
    # [recover-build 2026-07-09] # (and its recursion, which re-enters this guard) for valid nodes.
    'func_8004F31C': '{ if (xg2_f31c_guard(rdram,ctx)) return; }',
    # [recover-build 2026-07-09] # diag+guard: skip the scene-asset fixup when the asset is half-loaded (record count set but
    # [recover-build 2026-07-09] # record base NULL) — characterizes the corruption and lets race-init continue past it.
    'func_8004F4AC': '{ if (xg2_f4ac_guard(rdram,ctx)) return; }',
    # [recover-build 2026-07-09] # guard the callback-manager list iterator: keep ORIGINAL func_80097430 behavior so camera/HUD
    # [recover-build 2026-07-09] # callback sequencing remains intact, but skip only if the manager pointer itself is invalid.
    'func_80097430': '{ if (xg2_97430_guard(rdram,ctx)) return; }',
    # [recover-build 2026-07-09] # diag: dump the callback node before handler func_8012D818 runs (find which fields are garbage)
    # [recover-build 2026-07-09] 'func_8012D818': 'xg2_dbg_cbnode(rdram,ctx);',
    # [recover-build 2026-07-09] # diag: log func_800F1604's recomp start index (discriminate start-computation bug vs walk bug)
    'func_800F1604': 'xg2_dbg_f1604start(rdram,ctx);',
    # [recover-build 2026-07-09] # diag: log the id4 thread arg + its message queue [arg+4] at entry (NULL-queue crash investigation)
    'func_800541C0': 'xg2_dbg_id4arg(rdram,ctx);',
    'func_800602A0': 'xg2_dbg_id5arg(rdram,ctx);',
    'func_800576FC': '{ if (xg2_576fc_guard(rdram,ctx)) return; }',
    'func_8010A2BC': '{ if (xg2_10a2bc_guard(rdram,ctx)) return; }',
    'func_80104838': '{ xg2_hudtex_trace(rdram,ctx,"04838"); }',
    'func_801079BC': '{ xg2_hudtex_trace(rdram,ctx,"079BC"); }',
    'func_80109CE8': '{ xg2_hudtex_trace(rdram,ctx,"09CE8"); }',
    # [recover-build 2026-07-09] # func_80137228 = chase-camera / per-object transform build (called from func_80097F10
    # [recover-build 2026-07-09] # camera dispatcher). Writes to arg0+0x228+0x71 (= +0x299). When arg0 is NULL/uninitialized
    # [recover-build 2026-07-09] # (race-init aborted early in our recomp) the write faults and kills the render thread,
    # [recover-build 2026-07-09] # leaving camera + HUD blank -- the "race starts but camera/HUD don't show up" symptom.
    # [recover-build 2026-07-09] # Skip on a bad object pointer so the dispatcher advances past the unbuilt object
# [recover-build 2026-07-09] # (mirror of xg2_fc670_/xg2_576fc_ guards).
'func_80137228': '{ if (xg2_137228_guard(rdram,ctx)) return; }',
    # [recover-build 2026-07-09] # menu selection dispatcher @0x800C99F4 (unlabeled; a1 = menu struct, [a1+0xC] = item->mode table,
    # [recover-build 2026-07-09] # a2 = case selector; case for launch writes mode to D_80184580 @0x800C9CA4). Dump the table.
    'func_800C99F4': '{ xg2_menu_dump(rdram, ctx); }',
    'func_800600D8': 'xg2_dbg_b1558(rdram,ctx);',
    # [recover-build 2026-07-09] # guard osSendMesg: skip when the queue is NULL (race-init owner not created), else forward to the
    # [recover-build 2026-07-09] # librecomp impl (preserves the scheduler thread-wakeup). 'return' skips the recompiled body.
    'func_8007CE48': '{ xg2_send_log(rdram,ctx); if (xg2_7ce48_guard(rdram,ctx)) return; osSendMesg_recomp(rdram, ctx); return; }',
    # [recover-build 2026-07-09] # guard the scene-graph child/sibling index iterator: when it would index an un-loaded record
    # [recover-build 2026-07-09] # (wild index) return its own -1 "none" sentinel so the race-init traversal terminates gracefully
    # [recover-build 2026-07-09] # instead of synthesising a ~84MB-out-of-range object pointer and crashing in func_800F1604.
    'func_800F02A4': '{ xg2_walkhop(rdram,ctx); if (xg2_f02a4_guard(rdram,ctx)) return; }',
    'func_800F035C': '{ xg2_sidetest(rdram,ctx); }',
    # [recover-build 2026-07-09] # [flood-guard] func_800EED34 is a recursive mesh-lighting flood-fill gated by a 64-byte visited
    # [recover-build 2026-07-09] # marker that can't uniquely cover the X-bridge's dense adjacency -> effectively unbounded
    # [recover-build 2026-07-09] # recursion (the real cause of the X-bridge livelock, confirmed via thread-suspend backtrace,
    # [recover-build 2026-07-09] # independent of the camera-anchor fix). func_800EFAB4 clears the marker once per top-level flood
    # [recover-build 2026-07-09] # (real reset point, called with no args) -> reset our call budget there; cap it inside the
    # [recover-build 2026-07-09] # recursive function itself.
    # [recover-build 2026-07-09] 'func_800EFAB4': '{ xg2_flood_reset(); }',
    # [recover-build 2026-07-09] 'func_800EED34': '{ if (xg2_flood_guard(rdram,ctx)) return; }',
    # [recover-build 2026-07-09] # func_800FC670 (race-update physics: force accumulation on object arg0) crashes reading arg0->unk50
    # [recover-build 2026-07-09] # when arg0 is NULL/uninitialized (an object/racer not set up). Skip when arg0 is out of RDRAM.
    'func_800FC670': '{ if (xg2_fc670_guard(rdram,ctx)) return; }',
    # [recover-build 2026-07-09] # func_8006D1EC = RENDERFN (the id4 3D scene render). Force a valid racer transform at render entry
    # [recover-build 2026-07-09] # (after physics NaN'd it) so the 3D scene + camera-build don't bail on NaN. TEST for the empty DL.
    'func_8006D1EC': '{ xg2_force_racer(rdram,ctx); xg2_camclamp(rdram,ctx); xg2_hudmode_restore(rdram,ctx); }',
    # [recover-build 2026-07-09] # PHYSICS NaN BISECTION (env XG2_NANCK): log bike pos/vel NaN state on entry to each physics sub-call,
    # [recover-build 2026-07-09] # in call order, to localize where the NaN is born. func_800F3F74 = frame start (race updater).
    'func_800F3F74': '{ xg2_exectrace(rdram,ctx,"frame_update",20); xg2_div650fix(rdram,ctx); xg2_bikeinit(rdram,ctx); xg2_nancheck(rdram,ctx,"FRAME"); }',
    # [recover-build 2026-07-09] # 1:1 execution trace (XG2_EXECTRACE) matching xg2_trace.js for the setup + collision chain.
    'func_800C9704': '{ xg2_exectrace(rdram,ctx,"menu_ExtremeContest",8); xg2_wheel_dump(rdram,ctx); }',
    'func_8004D434': '{ xg2_exectrace(rdram,ctx,"heap_alloc",40); }',
    'func_8004E670': '{ xg2_exectrace(rdram,ctx,"racer_init",20); }',
    'func_800F3840': '{ xg2_exectrace(rdram,ctx,"coll_faceSelect",20); }',
    'func_800503F8': '{ xg2_exectrace(rdram,ctx,"loader_dma",30); }',
    'func_800FDBFC': '{ xg2_bikeinit(rdram,ctx); xg2_nancheck(rdram,ctx,"DBFC"); }',
    'func_800FD824': '{ xg2_bikeinit(rdram,ctx); xg2_nancheck(rdram,ctx,"D824col"); }',
    # [recover-build 2026-07-09] # camnoceil FIRST: for the chase-cam call site it runs the body itself (reentrant) and filters
    # [recover-build 2026-07-09] # downward pushes (invisible overhead collision mesh); returns 1 -> skip the outer body.
    'func_800FDA98': '{ if (xg2_camnoceil(rdram,ctx)) return; xg2_bikeinit(rdram,ctx); xg2_nancheck(rdram,ctx,"DA98"); }',
    'func_800FE714': '{ xg2_bikeinit(rdram,ctx); xg2_nancheck(rdram,ctx,"E714"); }',
    'func_800F0134': '{ xg2_bikeinit(rdram,ctx); xg2_nancheck(rdram,ctx,"F0134nm"); }',
    'func_800F3050': '{ xg2_bikeinit(rdram,ctx); xg2_nancheck(rdram,ctx,"F3050"); }',
    'func_800F30A8': '{ xg2_bikeinit(rdram,ctx); xg2_nancheck(rdram,ctx,"F30A8"); }',
    'func_800F36D8': '{ xg2_bikeinit(rdram,ctx); xg2_nancheck(rdram,ctx,"F36D8"); }',
    'func_800F3938': '{ xg2_exectrace(rdram,ctx,"phys_collSetup",20); xg2_bikeinit(rdram,ctx); xg2_nancheck(rdram,ctx,"F3938"); }',
    'func_800FD748': '{ xg2_bikeinit(rdram,ctx); xg2_nancheck(rdram,ctx,"D748"); }',
    # [recover-build 2026-07-09] # race-config probe/override: log the mode the config populator switches on + racerCnt; override via XG2_RACEMODE.
    'func_800DE4B0': '{ xg2_exectrace(rdram,ctx,"raceConfig_populate",8); xg2_racecfg(rdram,ctx); }',
    # [recover-build 2026-07-09] # championship state machine (case 6-9 = Extreme Contest): log pass#, unkB80/B7C/B6C/16E8 per call.
    'func_800DEE78': '{ xg2_exectrace(rdram,ctx,"championship_state",8); xg2_dee78(rdram,ctx); }',
    # [recover-build 2026-07-09] # contest-screen per-frame handler (dispatches dee78 pass-2 when D_800E64BC==2): does it run?
    'func_800D2E34': '{ xg2_exectrace(rdram,ctx,"CONTEST_SCR",6); xg2_hudstate(rdram,ctx,"D2E34"); }',
    # [recover-build 2026-07-09] # the readiness check gating the pass dispatch: log its result the first few times.
    'func_800CC98C': '{ xg2_exectrace(rdram,ctx,"CC98C_ready",6); }',
    # the REAL dispatcher fn (recomp boundary; splat label missing) containing the D_800E64BC==2
    # -> dee78 pass-2 dispatch at 0x800D3338 and the confirm handler at 0x800D35B0.
    'func_800D2F2C': '{ xg2_exectrace(rdram,ctx,"CONTEST_DISP",6); xg2_hudstate(rdram,ctx,"D2F2C"); }',
    'func_800D479C': '{ xg2_hudstate(rdram,ctx,"D479C"); }',
    'func_800D39E0': '{ xg2_hudstate(rdram,ctx,"D39E0"); }',
    'func_800D3E24': '{ xg2_hudstate(rdram,ctx,"D3E24"); }',
    'func_800D40A8': '{ xg2_hudstate(rdram,ctx,"D40A8"); }',
    'func_800D4140': '{ xg2_hudstate(rdram,ctx,"D4140"); }',
    'func_800D41A0': '{ xg2_hudstate(rdram,ctx,"D41A0"); }',
    'func_800D422C': '{ xg2_hudstate(rdram,ctx,"D422C"); }',
    'func_800D4418': '{ xg2_hudstate(rdram,ctx,"D4418"); }',
    'func_800D44E0': '{ xg2_hudstate(rdram,ctx,"D44E0"); }',
    'func_800BA608': '{ xg2_hudstate(rdram,ctx,"BA608"); }',
    'func_800C5AA0': '{ xg2_hudstate(rdram,ctx,"C5AA0"); }',
    'func_800DE4B0': '{ xg2_exectrace(rdram,ctx,"raceConfig_populate",8); xg2_racecfg(rdram,ctx); xg2_hudstate(rdram,ctx,"DE4B0"); }',
    # overlay-side screen handler the 0x800E1794 descriptor points at (+0 = 0x800BA608).
    # [recover-build 2026-07-09] 'func_800BA608': '{ xg2_exectrace(rdram,ctx,"SCRH_BA608",6); }',
    # [recover-build 2026-07-09] # contest bootstrap: func_800DF880 routes to the contest screens (via func_800CCB8C) only when
    # [recover-build 2026-07-09] # D_800E1F48==0. Log the gate value at entry to see why the port never routes there.
    'func_800DF880': '{ xg2_exectrace(rdram,ctx,"CONTEST_BOOT",6); xg2_df880(rdram,ctx); }',
    'func_800CCB8C': '{ xg2_exectrace(rdram,ctx,"CONTEST_ROUTE",6); }',
    # the REAL wheel-confirm action dispatcher (switch on a2=action code 0..15, case 13 -> the path
    # that eventually reaches func_800DF880/contest bootstrap). Does it run at all in our port, and
    # with what action values, when navigating the contest menus?
    # [recover-build 2026-07-09] 'func_800CA550': '{ xg2_ca550(rdram,ctx); }',
    # [recover-build 2026-07-09] # func_800C974C = the actual OUTER dispatch that picks the action (jtbl_800B61E0 on $a2)
    # [recover-build 2026-07-09] # BEFORE the case handlers (L_800C9838/L_800C98D8/etc) and the deeper inner dispatch at
    # [recover-build 2026-07-09] # func_800C99F4 take over. Closes the instrumentation gap: xg2_wheel_dump is hooked on the WRONG
    # [recover-build 2026-07-09] # function (func_800C9704 = the tiny "start contest" wrapper), so the action code &$a2 never
    # [recover-build 2026-07-09] # showed up in any log. Logs a0/a1 + the action code + current mode (D_80184580) + the picked
    # [recover-build 2026-07-09] # jtbl destination so we can see which case handler was actually selected on each menu confirm.
    'func_800C974C': '{ xg2_exectrace(rdram,ctx,"WHEEL_DISPATCH",8); xg2_wheel2_dump(rdram,ctx); }',
    # [recover-build 2026-07-09] # track-struct watch: catch when D_80174BF8 (collision-data source) goes NULL for the race.
    'func_800521BC': '{ xg2_exectrace(rdram,ctx,"TRACK_LOAD",8); xg2_trackwatch(rdram,ctx,"521BC-in"); }',
    'func_80146CFC': '{ xg2_trackwatch(rdram,ctx,"after521BC"); }',
    'func_8004FC94': '{ xg2_trackwatch(rdram,ctx,"4FC94-rm"); }',
    # [recover-build 2026-07-09] # collision-query debug + fallback test on func_800F1604 (the per-frame track-surface query).
    'func_800F1604': '{ xg2_walkgate(rdram,ctx); xg2_exectrace(rdram,ctx,"COLL_QUERY",40); xg2_collquery(rdram,ctx); }',
    # [recover-build 2026-07-09] # collision walk SUCCESS path: fires when the walk finds a triangle (surface computed).
    'func_800F0600': '{ xg2_exectrace(rdram,ctx,"coll_SURFACE",40); xg2_collhit(rdram,ctx); }',
    # [recover-build 2026-07-09] # screen/state manager: log which screen descriptor (arg0) each transition targets.
    'func_800C9138': '{ xg2_screen(rdram,ctx); }',
    # [recover-build 2026-07-09] # race launch + race init: log if/when the actual race starts and with what racerCnt.
    'func_8005FF44': '{ xg2_exectrace(rdram,ctx,"RACE_LAUNCH",8); xg2_racephase(rdram,ctx,"LAUNCH"); }',
    'func_80052F5C': '{ xg2_exectrace(rdram,ctx,"RACE_INIT",8); xg2_racephase(rdram,ctx,"RACEINIT"); }',
    # [recover-build 2026-07-09] # watch known live-racer-count zeroing paths (D_80173C28 <- 0) to pinpoint transition reset source
    'func_8009F528': '{ xg2_rcnt_reset_watch(rdram,ctx,"9F528"); }',
    'func_800CD200': '{ xg2_rcnt_reset_watch(rdram,ctx,"CD200"); }',
    # [recover-build 2026-07-09] # camera-fix: scrub the chase camera to a valid parked pose right before the view matrix is built.
    'func_80097F10': '{ xg2_exectrace(rdram,ctx,"camera_dispatch",20); xg2_scenedbg(rdram,ctx); xg2_bikeinit(rdram,ctx); xg2_nanloc(rdram,ctx); xg2_camanchor(rdram,ctx); xg2_offroad_dbg(rdram,ctx); xg2_surffix(rdram,ctx); xg2_camfix(rdram,ctx); xg2_flycam(rdram,ctx); }',
}
# funcs that are routed via FORWARD can't also be instrumented (body replaced)

def main():
    if not os.path.exists(ORIG):
        shutil.copyfile(SRC, ORIG)
        print(f"saved pristine {ORIG}")
    txt = open(ORIG, encoding='latin1').read()

    # inject extern decls for the os*_recomp targets + the trace hook
    decls = "/* XG2_LIBULTRA_FORWARDS */\n"
    decls += "#ifdef __cplusplus\nextern \"C\" {\n#endif\n"
    decls += "void xg2_trace(const char* lbl, uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_stage_decompress_src(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_ai_len_mirror(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "int32_t xg2_render_vi_threshold(void);\n"
    decls += "void xg2_dbg_badcopy(uint32_t dst, uint32_t src, uint32_t sz);\n"
    decls += "void xg2_dbg_listins(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_dbg_e734(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_dbg_cblist(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_dbg_heapinit(uint32_t reqsize);\n"
    decls += "void xg2_dbg_cbinsert(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_dbg_hresolve(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_dbg_halloc(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_dbg_hinit(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_dbg_dc54(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_dbg_lzss(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_dbg_strtab(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_dbg_lhuf(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_lhuf_decode(uint8_t* rdram, uint32_t src_n64, uint32_t dst_n64, uint32_t textsize);\n"
    decls += "int xg2_lhuf_gate(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_dbg_b1bundle(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_dbg_b1asset(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_force_render(uint8_t* rdram);\n"
    decls += "void xg2_dbg_s2s3(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "int xg2_f31c_guard(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "int xg2_f4ac_guard(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_dbg_d4a8(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "int xg2_97430_guard(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_cb_trace(uint8_t* rdram, recomp_context* ctx, uint32_t handler);\n"
    decls += "void xg2_dbg_cbnode(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "int xg2_f02a4_guard(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_flood_reset();\n"
    decls += "int xg2_flood_guard(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "int xg2_fc670_guard(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_light_probe(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_rdram_dump(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_wheel_dump(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_wheel2_dump(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_hudtex_trace(uint8_t* rdram, recomp_context* ctx, const char* tag);\n"
    decls += "void xg2_df880(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_hud_force(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_hudmode_bridge(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_hudmode_restore(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_hudstate(uint8_t* rdram, recomp_context* ctx, const char* tag);\n"
    decls += "void xg2_contestmode(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_ca550(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "int xg2_camnoceil(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "int xg2_137228_guard(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_force_racer(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_nancheck(uint8_t* rdram, recomp_context* ctx, const char* tag);\n"
    decls += "void xg2_racecfg(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_dee78(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_trackwatch(uint8_t* rdram, recomp_context* ctx, const char* tag);\n"
    decls += "void xg2_exectrace(uint8_t* rdram, recomp_context* ctx, const char* name, int cap);\n"
    decls += "void xg2_collquery(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_collhit(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_walkgate(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_walkhop(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_sidetest(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_screen(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_racephase(uint8_t* rdram, recomp_context* ctx, const char* tag);\n"
    decls += "void xg2_rcnt_reset_watch(uint8_t* rdram, recomp_context* ctx, const char* site);\n"
    decls += "void xg2_bikeinit(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_div650fix(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_camfix(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_surffix(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_offroad_dbg(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_camanchor(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_camclamp(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_flycam(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_nanloc(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_dbg_f1604start(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "int xg2_7ce48_guard(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void xg2_dbg_id4arg(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "void osSendMesg_recomp(uint8_t* rdram, recomp_context* ctx);\n"
    for n in sorted(set(MAP.values())):
        decls += f"void {n}(uint8_t* rdram, recomp_context* ctx);\n"
    decls += "#ifdef __cplusplus\n}\n#endif\n"
    # place after the first #include line block
    m = re.search(r'(#include[^\n]*\n)(?!#include)', txt)
    ins = m.end() if m else 0
    txt = txt[:ins] + decls + txt[ins:]

    patched = 0
    for fn, osn in MAP.items():
        pat = re.compile(
            r'RECOMP_FUNC void ' + re.escape(fn) +
            r'\(uint8_t\* rdram, recomp_context\* ctx\) \{.*?\n;\}', re.DOTALL)
        repl = (f'RECOMP_FUNC void {fn}(uint8_t* rdram, recomp_context* ctx) {{ '
                f'{osn}(rdram, ctx); /*->librecomp*/ ;}}')
        txt, n = pat.subn(repl, txt)
        if n != 1:
            print(f"WARN: {fn} matched {n} times (expected 1)");
        else:
            patched += 1
            print(f"forwarded {fn} -> {osn}")

    # INSTRUMENT: insert a trace call right after the function's opening brace (body kept).
    instr = 0
    for fn, lbl in INSTRUMENT.items():
        if fn in MAP:  # forwarded funcs can't also be instrumented
            continue
        pat = re.compile(r'(RECOMP_FUNC void ' + re.escape(fn) +
                         r'\(uint8_t\* rdram, recomp_context\* ctx\) \{)')
        txt, n = pat.subn(r'\1 xg2_trace("' + lbl + '", rdram, ctx);', txt)
        if n == 1:
            instr += 1; print(f"instrumented {fn} -> trace '{lbl}'")
        else:
            print(f"WARN: instrument {fn} matched {n} (expected 1)")

    # PREPEND: insert raw C right after the function's opening brace (body kept).
    prep = 0
    for fn, code in PREPEND.items():
        if fn in MAP:
            continue
        pat = re.compile(r'(RECOMP_FUNC void ' + re.escape(fn) +
                         r'\(uint8_t\* rdram, recomp_context\* ctx\) \{)')
        txt, n = pat.subn(r'\1 ' + code.replace('\\', '\\\\'), txt)
        if n == 1:
            prep += 1; print(f"prepended code into {fn}")
        else:
            print(f"WARN: prepend {fn} matched {n} (expected 1)")

    # APPEND: insert raw C right before the function's closing brace (restores dropped fall-throughs).
    app_n = 0
    for fn, code in APPEND.items():
        pat = re.compile(r'(RECOMP_FUNC void ' + re.escape(fn) +
                         r'\(uint8_t\* rdram, recomp_context\* ctx\) \{.*?)(\n;\})', re.S)
        txt, n = pat.subn(lambda m: m.group(1) + '\n    ' + code + m.group(2), txt, count=1)
        if n == 1:
            app_n += 1; print(f"appended fall-through into {fn}")
        else:
            print(f"WARN: append {fn} matched {n} (expected 1)")

    # WALL #3 CORE FIX attempt (2026-06-24): relocate the handle POOL off 0x800E6E40 so the OVERLAY#3
    # data baked there (read by the race scene, e.g. func @0x800E9C78) survives. func_80063650 is the
    # ONLY place that puts the pool at 0x800E6E40 (base = r3(0x800E0000)+0x6E40); everything else uses
    # the pool via poolHead(D_801823DC)/the CF8 handle table, which is relocatable. Move pool base to
    # 0x80E06E40 (free RDRAM, clear of the 0x80800000 decompress scratch). Both lines are unique.
    # REVERTED: PJ64 oracle shows real HW keeps the pool at 0x800E6E40 (poolHead 0x800EC400) with
    # 0x800E6E40=0x45400000, same as the recomp — there is NO overlay#3/pool conflict. Pool relocation
    # diverged from real HW and didn't help; disabled.
    REPLACE = {
        # The main loop renders a frame once D_800924D0 (retraces since the last frame) reaches 2, which
        # caps the game at 30 fps. The threshold comes from the Internal Framerate setting instead.
        "    // 0x80055C18: slti        $v0, $v0, 0x2\n    ctx->r2 = SIGNED(ctx->r2) < 0X2 ? 1 : 0;\n":
        "    // 0x80055C18: slti        $v0, $v0, 0x2\n    ctx->r2 = SIGNED(ctx->r2) < xg2_render_vi_threshold() ? 1 : 0;\n",
        # func_800BD958 (the bike-select "customize" screen handler) ends in jr $ra with the stack
        # restore in its delay slot at 0x800BE064, but a symbol there split that slot off into
        # func_800BE064, so every call leaked 0x38 bytes of stack. Pressing R on Select Bike then read a
        # caller's local from the wrong slot, sized an allocation from it and crashed.
        "    // 0x800BE060: jr          $ra\n    return;\n":
        "    // 0x800BE060: jr          $ra\n    // 0x800BE064: addiu       $sp, $sp, 0x38 (delay slot)\n    ctx->r29 = ADD32(ctx->r29, 0X38);\n    return;\n",
    }
    repl = 0
    for a, b in REPLACE.items():
        c = txt.count(a)
        if c == 1:
            txt = txt.replace(a, b); repl += 1; print(f"replaced {a!r}")
        else:
            print(f"WARN: replace anchor matched {c} times (expected 1): {a!r}")

    open(SRC, 'w', encoding='latin1').write(txt)
    print(f"wrote {SRC}: {patched} forwarded, {instr} instrumented, {prep} prepended, {app_n} appended, {repl} replaced")

if __name__ == '__main__':
    sys.exit(main())
