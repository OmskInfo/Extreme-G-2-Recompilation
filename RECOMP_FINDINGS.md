# Extreme-G 2 (N64, USA) → PC via N64Recomp + RT64 — Complete Findings & Discoveries

Exhaustive engineering log of the static-recompilation port of *Extreme-G 2* (Acclaim/Probe, 1998),
from "boots but black screen" to "renders the full intro + menus + 3D scenes." Two threads are
documented to the last detail:

1. **Rendering** — the render wall, how real pixels appear, and how the race scene loads.
2. **Controller Pak** — the boot "no Controller Pak Found" dialog: why it appears and how it's handled.

Plus the full supporting reference (build, architecture, codecs, threading, render pipeline, memory
map, oracle, tooling, every boot/asset wall with addresses, the libultra forward map, all live
diagnostics, and remaining work).

> Companion running log with even more blow-by-blow history: the project memory note
> `xg2-recomp-walls.md`. OpenXG2 (the separate clean-room engine) RE lives in its own notes
> (`xg2-camera-re`, `xg2-collision-mesh`, `xg2-bike-cmp`) and is summarized only briefly at the end.

---

## 0. Current state (TL;DR)

- The recomp **boots fully and renders real game frames**:
  **legal/copyright screen → Extreme-G 3D logo (animated) → Acclaim 3D logo (animated) →
  "EXTREME CONTEST" menu → "SELECT DIFFICULTY" → "SELECT BIKE" (spinning 3D bike) → 3D menu/garage
  scenes.** Captured in `seq_*.png`, `confirm_*.png`, `long_*.png`, `pak_*.png`.
- Audio runs (~60 Hz RSP audio tasks); VI framebuffer is set; RT64 interprets the game's own F3DEX2
  display lists (full combiner/blender).
- The game submits real graphics display lists every frame (`[rt64] send_dl …`); RT64 creates the
  color framebuffers at `0x00000400` and `0x00025C00` (the two display buffers).
- **Race entry** (after Select Bike) is the current frontier: race-init's scene assets now decode
  correctly, but a deeper per-callback cascade still needs work to fully enter a live race.
- The **"no Controller Pak Found" boot dialog** is auto-dismissed (always-on input pulse). Proper pak
  emulation is scoped below; groundwork (librecomp `osPfs*` + enum) is in place.

### Build & run
```
python tools/patch_libultra.py          # regenerates RecompOutput/boot_code.c from boot_code.c.orig
cd app/build && ninja xg2.exe           # rebuilds RT64 lib separately: cd RT64/build && ninja rt64
cp app/build/xg2.exe /c/Users/pi/game/xg2.exe
```
Run from `C:\Users\pi\game` (needs `xg2.z64`/`Extreme-G XG2 (USA).n64` + `extracted/` in cwd):
- **Prefer PowerShell `Start-Process`.** Rapid Bash `timeout ./xg2.exe` launches can fail with exit
  127 (GPU re-init churn between fast successive launches).
- `XG2_AUTOSTART=1` env var enables a scripted auto-play that drives all the way toward a race.

---

## 1. Architecture of the port

- **N64Recomp** statically recompiles the N64 MIPS into C (`RecompOutput/boot_code.c`, 1350 funcs,
  `.text` VRAM `0x8004BA20..0x8016C1C4`). One `recomp_context` per thread; GPRs are `ctx->rN`
  (r4–r7 = a0–a3, r16–r23 = s0–s7, r29 = sp, r31 = ra, r2 = v0).
- **Memory access macros:** `MEM_W(off,reg)` reads a native 32-bit word at `reg+off` (RDRAM is stored
  byteswapped per-word so native reads give the correct N64 word). `MEM_H` XORs the byte offset with
  `^2`, `MEM_B` with `^3`. RDRAM host span is large (≈512 MB); the game only uses the low 8 MB, so
  `0x80800000+` is free scratch.
- **ultramodern + librecomp** (in `N64ModernRuntime/`) provide the host runtime: cooperative thread
  scheduler, message queues, VI/SP/DP/SI events, input, and libultra reimplementations (`*_recomp`).
- **RT64** (`RT64/`, Vulkan-only build here) is the HLE renderer: it parses the game's F3DEX2 DLs
  itself. Linked as a prebuilt static lib `RT64/build/rt64.a`.
- **The XG2-specific glue** lives in:
  - `tools/patch_libultra.py` — the central patch tool. Regenerates `boot_code.c` from
    `boot_code.c.orig` each build, applying: `MAP` (forward a recompiled libultra entry to a
    librecomp/ultramodern bridge), `INSTRUMENT` (prepend a trace, keep body), `PREPEND` (inject raw
    C at function entry, keep body), `REPLACE` (literal string replace).
  - `app/main.cpp` — RT64 wiring, the C-port LHUF decoder, the PI bridge, input, diagnostics, guards.
  - `app/rt64_render.cpp` — the RT64 `RendererContext` (send_dl / update_screen).
  - `runtest/stubs.c` — stubs for libultra HW functions that have no recomp body.

### libultra forward map (`MAP` in `tools/patch_libultra.py`) — what's bridged
- Threads/sync: `func_8007D0E8`=osStartThread, `func_80087138`=osGetThreadPri, `func_8007D008`=
  osSetThreadPri, `func_8007CD08`=osRecvMesg (wrapped `xg2_osRecvMesg`), `func_8007CE48`=osSendMesg,
  `func_8007C848`=osStopThread, `func_8007CF98`=osSetEventMesg.
- VI: `func_80086DD8`=osCreateViManager, `func_800872A8`=osViSetEvent, `func_800876D8`=osViSwapBuffer
  (writes `__osViNext->framep +0x4`; its args `0x400`/`0x25C00` are the DL render targets),
  `func_80087318`=osViSetMode (writes `+0x8`).
- Controller (SI): `func_80088048`=osContInit, `func_80087DE8`=osContStartReadData,
  `func_80087EAC`=osContGetReadData. (`func_80087C78`=`__osSiRawStartDma` is an ignored stub routed
  in `stubs.c` → `xg2_si_rawdma`.)
- RSP: `func_80086A44`=osSpTaskLoad (no-op in librecomp), `func_80086BD4`=osSpTaskStartGo
  (→ `ultramodern::submit_rsp_task`).
- PI/DMA: `func_8008D0A8`=`__osEPiRawStartDma` → `xg2_pi_rawdma` (custom ROM→RDRAM bridge; the single
  choke point so all DMAs complete through the manager's normal flow).
- `osCreateThread` (`func_8007BD08`) is stubbed/logged in `stubs.c`.

> **Important architectural consequence:** because `osContInit` is bridged to librecomp, the game's
> *internal* libultra controller globals are never populated — this is the root of the Controller Pak
> issue (see §4).

---

## 2. Rendering — THE RENDER WALL and how it fell

### 2.1 The decisive fix — RT64 present framebuffer match
For a long time the screen was black although the game was running. The truth, found by tracing RT64:

- The game **was** submitting display lists all along. The old `dl=0` heartbeat counted the wrong
  thing. RT64 was interpreting them and **creating the color framebuffers** at the two display
  buffers — confirmed by `[rt64colorimg] NEW addr=0x00000400` and `addr=0x00025C00` (320×240, 16-bit).
- The blank screen was an **RT64 presentation mismatch**: `present.screenVI.fbAddress()`
  (`RT64/src/hle/rt64_vi.cpp`) deliberately backs the VI origin off by **one row**
  (`0x25C00 → 0x25980`) to undo the typical "filter row" padding many games use. **XG2 sets the VI
  origin equal to the color-image base (no padding).** So the exact-match `FramebufferManager::find()`
  missed the GPU framebuffer and `viFb` came back `NULL`. Present then fell back to the
  **`present.storage` RDRAM snapshot, which is black** — because RT64 HLE renders into GPU render
  targets, not back into RDRAM.
- **Fix** (`RT64/src/hle/rt64_present_queue.cpp`, ~line 144):
  ```cpp
  viFb = fbManager.find(present.screenVI.fbAddress());
  // [XG2] origin == color-image base (no filter-row padding); fall back to the raw origin
  if (viFb == nullptr) {
      viFb = fbManager.find(present.screenVI.origin);
  }
  ```
  `viFb` now resolves to the real GPU framebuffer (e.g. `origin=0x25C00 → viFb=non-null`), and the
  actual rendered target is presented. **This single fallback is what put pixels on screen.**

- **Time-sink gotcha:** the `[rt64present] fbSize=…garbage…` logs were a **printf artifact** —
  `hlslpp::uint2 .x/.y` are SIMD swizzle proxies that print junk through C varargs. Cast to
  `(uint32_t)` first. The proof the size was always fine: `present.storage.size() == 153600 ==
  320×240×2`.

### 2.2 The scheduler was NOT broken (a discarded theory)
A long-running theory blamed "host threads don't match the N64." Wrong. ultramodern's scheduler is
**cooperative**: exactly one thread holds the baton; switches happen only at `os*` syscalls
(`osRecvMesg`/`osSendMesg`/`osStartThread`/`osSetThreadPri`/blocking queue ops, via
`check_running_queue` which preempts only a **strictly higher-priority** queued thread). It's
deterministic at the game-thread level. The only async inputs are **external messages** from host
event threads (VI/SP/DP/PI/AI/SI/Timer), flushed via `dequeue_external_messages` at each syscall.
Non-deterministic *crashes* were memory-corruption symptoms, not scheduler bugs. (`run_next_thread`,
`swap_to_thread`, `pause_self`/`yield_self` in `ultramodern/src/threads.cpp`/`scheduling.cpp`.)

### 2.3 Render pipeline map (how a frame is built)
- **id3 = game thread** (`func_8004E21C` entry → main loop `func_8005566C`), event-driven on queue
  `D_80174708`. Per frame, the message-type-1/2 handler (inline at `0x8005594C`) does VI/framebuffer
  setup + the s2/s3 buffer-state gate, and sends commands to the **id4 render thread**
  (`func_800541C0`, queue `D_80174730`): `0x13`=race-init (`func_80052F5C`), `0x14`/`0x16`=racer
  setup (`func_8012A290`), **`0x17`=RENDER** → `func_8006D1EC` (per-screen) → `func_8006C128` (the
  F3DEX DL builder: emits `G_RDPFULLSYNC` etc.).
- The scene-draw handler `func_80053F00` is invoked via a **function pointer in a game-state→handler
  table** (recursive draw-by-index over `D_8016DFD8[idx]` / `D_8017CA08[idx*6]`).
- RSP tasks: `ultramodern::submit_rsp_task` routes `M_GFXTASK` to RT64 (`send_dl`) and other tasks to
  the SP task thread. `gfx_thread_func` (`ultramodern/src/events.cpp`) calls `sp_complete()`/
  `dp_complete()` and `renderer_context->send_dl(task)` / `update_screen()`.
- **VI register flow:** RT64's `core.VI_*_REG` point at ultramodern's `events_context.vi.regs`
  snapshot. `app/rt64_render.cpp::update_screen()` gates scanout (`if VI_ORIGIN==0 || width==0
  return`). A `[XG2 TEMP]` block in `events.cpp::update_vi()` synthesizes a standard NTSC 320×240
  16-bit VI config when the mode reads bogus (width 0 or >700) — but in practice the game's real VI
  mode reads correctly (`VI_WIDTH=0x140`, `VI_STATUS=0x311E`, origin toggling `0x400`/`0x25C00`), so
  the synth path is not needed.

### 2.4 The race-load fix — LHUF decoder read the WRONG source
"Crashes after selecting the bike → transition to race" had a concrete root cause:

- The C-port LHUF decoder `xg2_lhuf_decode` (`app/main.cpp`) chose its compressed source with a
  heuristic: **`offset >= 8MB → read ROM` else `→ read RDRAM`**.
- The **race-scene assets are LHUF-compressed at ROM offsets BELOW 8 MB** (raw cartridge offsets with
  high bits 0 — e.g. `0x18CA20`, `0x18CAA0` (size `0x3E20`), `0x18F2E0` (size `0x1224`, → object at
  `0x80369C10`), `0x1908A0` (→ `0x8036D300`, size `0x1E20`), `0x191E60` (→ `0x8036F120`), `0x192320`,
  `0x1937A0`). The decoder read **uninitialized RDRAM** at those offsets instead and produced
  **`0x74`-heavy garbage**, written byte-by-byte (via `MEM_B`) **over the scene-object region
  `0x80362xxx–0x8036Fxxx` and the bundle base `0x8036E2E0`.**
- **How it was caught:** a guard-page write-watch armed on the bundle base `0x8036E2E0` logged the
  byte-by-byte `0x74` writes (`0x00000588 → 0x74000588 → 0x74740588 → 0x74747474`) with the caller
  chain `func_8005B224`(LHUF) ← `func_8005BDB4` ← `func_800503F8` ← `func_800521BC` ←
  `func_80052F5C`(race-init) ← `func_800541C0`(id4). Confirmed offline with `tools/lhuf.py`:
  `lhuf.decompress(ROM[0x18F2E0], 0x1224, 0)` yields valid object data (`74000000 0000000b …`, only 3
  `0x74` bytes in 4644), **not** garbage — i.e. ROM is the correct source.
- **Fix** (`app/main.cpp::xg2_lhuf_decode`): **always read from ROM.** Every non-skipped LHUF source
  is a raw cartridge offset; the overlay decodes that genuinely need skipping return *before* the
  decoder (see §3). After the fix, scene objects decode correctly and race-init advances far past the
  old `func_8004F31C` / `func_8004F4AC` garbage crash.
  ```cpp
  uint32_t off = src_n64 & 0x1FFFFFFF;
  auto romspan = recomp::get_rom();
  s.use_rom = 1; s.rom = romspan.data() + off; s.comp_len = romspan.size() - off;  // always ROM
  ```
- **Why the corruption looked like "tttt":** `0x74747474` ("tttt") never appears in the ROM
  (verified). It was a runtime artifact of decoding uninitialized RDRAM. The PJ64 oracle confirmed
  that on real hardware `0x80362xxx–0x8036Fxxx` holds real race geometry: display lists
  (`DE000000 8026E430 …`), vertex data, and floats (matrices/normals like `3F5D4BF3`≈0.86).

### 2.5 Remaining render/race frontier (the cascade after the LHUF fix)
race-init now reaches the callback sweep **`func_80097430`** (iterates the callback-manager list at
`D_8018D328` via `[mgr+8]`, `mgr=0x800DF6F0`). It crashes at `+0x350`: a handler called via
`jalr [node+0]` inside the loop mutates/corrupts the list mid-iteration (operating on race data). The
manager itself is valid now (allocated 0x24 bytes by `func_80097040`, which fills `[mgr+8]=0`).
Skipping the whole sweep blacks the screen (it drives render callbacks); the next crash after skipping
is **`func_800F1604 +0x1177`**. So a series of per-handler race-init issues remain before a live race
fully renders. Guards added (defensive; skip on out-of-range pointers): `xg2_f31c_guard`
(`func_8004F31C`), `xg2_f4ac_guard` (`func_8004F4AC`), `xg2_97430_guard` (`func_80097430`).

### 2.6 THE BLACK-RACE FIX (2026-07-07) — our own skip-list starved the race physics of its rodata
The race reached rendering but drew black: the racer's position went NaN on the first physics frames.
**Root cause, fully proven end-to-end:**

- **Symptom chain:** racer bike struct (`0x80170880`) pos → NaN → camera NaN → 3D scene culled → black.
- **The collision walk was the NaN source.** `func_800F1604` (per-frame track-surface query) walks
  triangle-to-triangle using the side test `func_800F035C`, which scales the triangle's normal shorts
  (`+0xC/0xE/0x10`) by the rodata float **`T_FLT_800E6F98`** before two cross products
  (`func_80057B74`). In our RDRAM that float read **`0x000014B0` = 7.4e-42** (denormal ≈ 0):
  normal×0 → zero cross → `func_80057B74`'s degenerate path emits `(eps=1.0, 0, 0)` → side test
  becomes `sign(P.x − vtx.x)`, positive across the whole vertex strip → **the walk marches forward
  forever** (hop log: 0→1→2→…→428), lands on a far/degenerate triangle → surface math NaN.
  (`func_800F0600`'s fallback constants `T_FLT_800E6FC4/C8/CC` were garbage too.)
- **Why the data was garbage:** `0x800E6F98` sits in **overlay#3** (`0x800E6E40`, size `0x85388`,
  spanning the physics code+rodata up to the heap base `0x8016C1C8`). The game time-multiplexes that
  region: at menu time a **string table** is LHUF-decoded to `0x800E6E40` (len `0x55B4`, ROM
  `0xA92450` — the increasing u32s `0x13D6, 0x13F4, …` are string offsets, correct for menus, same on
  real HW); at **race load** the game re-decodes the full physics overlay (`dst=0x800E6E40
  sz=0x85388 src ROM 0x54C30`), restoring the real constants (`T_FLT_800E6F98 = 0x39800000 = 1/4096`).
  **Our LHUF skip-list (§3) blocked exactly that race-load decode**, so race physics read menu
  string-table bytes as math constants.
- **The skip predates the correct decoder:** it was added when the recompiled LHUF decoder produced
  garbage (pre-§2.4). With the faithful C decoder reading ROM, the decode writes the same bytes real
  hardware has — the protection was obsolete and harmful.
- **Fix:** `xg2_lhuf_gate` (`app/main.cpp`, called from the `func_8005B224` PREPEND) still skips
  overlay#1/#2 but **allows the overlay#3 decode by default** (`XG2_SKIP_OVL3` env restores the old
  skip for debugging). Verified: `[watch6F98]` flips `0x14B0 → 0x39800000` at race load (t≈13s), the
  collision walk converges in **2 hops** (identical to PJ64), racer NaN count **0**, bike starts at
  the true start line (`x≈9031`; PJ64 `≈9092`), race renders and plays (screenshot confirmed). The
  `XG2_COLLFIX` state-preserve hack is **no longer needed** (walk self-recovers).
- **Method that found it:** 1:1 execution trace (PJ64 `xg2_walk.js` + our `XG2_EXECTRACE`/`XG2_COLLDBG`
  hooks) proved setup + per-frame call args byte-identical, isolating the divergence to data; a
  walk-hop tracer exposed the runaway; replicating the side-test math in-hook exposed the scale
  constant; a lifecycle watch + writer-watch on `0x800E6F98` caught the string-table decode and the
  blocked overlay decode.

**Race-GO crash — FIXED same day (two parts):** with no debug env vars the game crashed ~3–6 s after
race start (last heartbeat ~18–19 s). The crash-handler backtrace + `nm` resolution pinned it to
**`RT64::Interpreter::processDisplayLists+0x50`** (render thread): a display list submitted right at
GO walks past the end of RDRAM (guard logs show the DL pointer reaching offset exactly `0x800000`
without hitting `G_ENDDL`; the original fault read `rdram+0x40000000` after a wild jump). Real
hardware just fetches junk; RT64 dereferenced host-side and died. The `[hmgr]` pool dump in the crash
report (garbage free-list `0xACE28690`) was routine crash diagnostics — a red herring, not the cause.
Fixes:
1. **`RT64/src/hle/rt64_interpreter.cpp`**: bound the `dl` pointer to `[RDRAM, RDRAM+8MB)` in the
   interpreter loop; on escape, log `[rt64-guard] DL pointer escaped RDRAM` and terminate the list
   (console-equivalent behavior). NOTE: RT64 builds as a **separate library** (`RT64/build/rt64.a`,
   `ninja -C RT64/build`) — `app/build` does NOT track RT64 sources; forgetting this links a stale
   lib and the "fix" silently does nothing.
2. **`tools/patch_libultra.py`**: removed the old `+0x20` handle-pool alloc pad (`func_80063730`) —
   it shifted our pool layout vs real HW (`poolHead 0x800EC420` vs real `0x800EC400`); faithful sizes
   restore the real-HW layout. (The LZSS-overshoot clobber it worked around was likely a symptom of
   the pre-§2.4 garbage decodes.)
Verified: 2×75 s runs with no debug flags survive well past the old 19 s wall, racer physics valid,
guard fires ~16× at race start and play continues. The escaping DL itself (why one race-start list
lacks a terminator — real behavior vs recomp-side data gap) is a low-priority follow-up; the guard
makes it harmless.

**Post-fix regression hunt (same day) — three lessons that mattered:**
1. The RDRAM bound for the DL guard must be librecomp's allocation (512MB, `addresses.hpp mem_size`),
   NOT the console 8MB — this port keeps data above 8MB (decompress scratch `0x80800000`). An 8MB
   bound truncated legitimate race DLs (loading-screen "flash", empty race).
2. The guard also needs a **command budget** (4M cmds): a runaway list NOP-walking zeroed memory
   otherwise walks up to 512MB per task (64M iterations → ~5 fps, black frames).
3. **The real "race never starts" culprit was our own default-ON band-aids** `xg2_force_racer` and
   `xg2_camfix` (pre-black-race-fix era): they pin the racer/camera to a parked pose every frame,
   which with HEALTHY physics fights the live game (bike bouncing at the fly-around pos, scene never
   built, runaway/empty DLs downstream). Both are now opt-in via `XG2_FORCE=1` (`XG2_NOFORCE` is
   gone). Found by a control run replaying the exact env combo of the known-good session on the
   current binary → played fine → bisect pointed at the flags, not the code. The `+0x20` pool pad
   (restored) stays: without it race-scene allocations read garbage free-list headers after the
   overlay#3 decode.
Final verification: pure default launch (no debug env) → race starts (GO gate screenshot), 30 fps,
0 guard hits, 0 crashes, 75 s clean.

### 2.7 Controls + camera-rail bug (2026-07-08) — race is drivable; camera polish in progress
**Controls (FIXED):** START was never mapped to the keyboard (only A/B/Z/L/R/D-pad/C-buttons in
`xg2_get_input`). The old always-on controller auto-press (`xg2_osContGetReadData`) was silently
supplying START, so nobody noticed until auto-press was made opt-in (`XG2_AUTOPRESS`). Fix: `Enter`/
`Space` → START (0x1000). Auto-press + its counter-hacks (main-menu pin, in-race START-suppress) are
now gated behind `XG2_AUTOPRESS`; the parked-pose forces (`xg2_force_racer`/`xg2_camfix`) behind
`XG2_FORCE`.

**Intermittent crash (FIXED):** a black-race-era "nanhunt" experiment in the heartbeat MONITOR thread
was zeroing NaN fields in the racer struct (0x80170880) every 1.5 s — a data race vs the physics
thread writing the same struct. Removed; monitor diagnostics are read-only now.

**Camera dips under the track at parallel-rail seams (X-bridge right lane, open shortcut) — PARTIAL:**
- The chase camera dispatcher `func_80097F10` runs its OWN collision walk (`func_800F1604` ×7). The
  collision walks the **0x38-byte "ribbon" route line** (NOT the 12-byte triangle mesh) — so both bike
  and camera follow the route line. Where the track crosses over itself, the camera's persistent
  collision state `0x80090FEC` (= camera 0x80090EA0 + 0x14C) latches onto the wrong route segment and
  can't walk back. Debug map (`XG2_CAMMAP`) showed it live: bikeSeg=577 but camSeg=1 (the start
  straight that passes over the X-bridge), red "camera line" shooting across the map.
- Mesh + BIKE collision are 1:1 correct (verified vs PJ64). `surf` (bike+0x298) magnitude spiking to
  4+ and the camera dipping ~350 on loops are BOTH normal (real HW does the same) — red herrings.
- **Eye math** (`func_80097F10` @0x80098D54–0x80098E28, read from disasm; m2c can't — jump table):
  `eye = target(s3+0xC/10/14) + offset(from surface)`, then `dir = normalize(eye−target)`,
  `dist f20 = |eye−target|`, adjust f20 by a curve if close, final `eye = target + f20·dir`. So a
  wrong-edge surface (wrong offset) is exactly what sinks the eye.
- **Fix (`XG2_CAMANCHOR`, surface-arg override in `xg2_collhit`):** capture the BIKE's real 3-segment
  surface triangle from its own `func_800F0600` call (arg2=r6, arg3=r7, arg4=@caller_sp+0x10; the hook
  runs BEFORE `sp-=0x128`, so ctx->r29=caller_sp) into `g_bike_s2/s3/s4`. When the camera's
  `func_800F0600` (a0=0x80090FEC) resolves to a segment **physically >2500u** from its query point
  (arg1) OR (height-aware) **up.y>0.85 && |camSegY−bikeSegY|>150** OR **camRail ≠ bikeRail**, rewrite
  arg2/arg3/arg4 to the bike's triangle → camera surface comes from the bike's rail. The override
  is phase-gated to racing (`R(0x80181E48) == 0u`) so attract-mode cinematics are not perturbed.
  **Must use 3 distinct segments** —
  collapsing them = degenerate triangle = NaN = black screen. Physical distance (not route-index) is
  the right crossover test — index distance false-fires on legit overhead ramps.
- **RESULT on first build:** main X-bridge under-track + shortcut FIXED; the new rail-id test fires
  at the EXIT cross-edge (`camRail=5/0` vs `bikeRail=0/5` confirmed mismatch IS real). **Residual
  symptom on cross-edges reported by the user:** sustained eye-spring overshoot + "camera far
  behind" feel. **Iterator (2026-07-08 session, options (a) + custom PIVOTs):**
  - **vel = 0** (option a) — eye-spring has no inertia on the sustained ~1440 override fires / 200 s,
    X-bridge test → camera trails the bike; user reported "camera went far away behind the bike".
  - **vel *= 0.25** (`_surgery_vel_decay.py`) — effective retention `0.25 * 0.8 = 0.20` (4× more
    aggressive than the spring's normal 0.80); spring severely under-damped; eye still trails.
  - **vel *= 0.5** (`_surgery_vel_decay_50.py`) — effective 0.40 (closer to natural); eye catches up
    but still lags long runs. The one-shot `[vel-verify]` probe (line ~1454) confirmed the
    velocity-offset assumption: `vel.x=-53.5, vel.y=+0.355, vel.z=-23.3` finite floats.
  - **PIVOT-A `anchor = false` hard-disable** (`_surgery_pivot_a_disable.py`) — bench A/B baseline:
    eye=(22781.2,184.7,4805.2) only 340 u from bike at (22440.5,7.0,4981.2). NO overshoot, NO
    visible dip return in `[dip-hunt]`. **CURRENT DEFAULT state.** XG2_CAMANCHOR and
    XG2_CAMANCHOR2 env vars no longer change behavior at runtime; they are kept as documentation
    opt-ins for bisective testing only.
- **Diagnostic insight (the late, useful one):** what was previously read as "20,000 u eye
  overshoot" in `[cammode]` (eye ≈ (22670.5, 172.3, 4170.9) when bike at (-7000, 1100, 6500)) was
  **absolute world-coords at different track sectors**, NOT relative-to-bike distance. The
  eye-spring was fine; the diagnostic interpretation was wrong. The user's reported "EXIT dip"
  was either the camera riding-high above the bike (normal chase-cam Y offset, observed in
  `[dip-hunt]`: `eyeY=1106, bikeY=927` ⇒ eye 179 u above bike on `wrongRail=1` segment 938) or
  mis-attributed to the override when another recomp path (`xg2_surffix`/`xg2_camfix`/
  `xg2_force_racer`) was the real fix.
- **`[dip-hunt]` always-on probe** lives in `xg2_collhit` BEFORE the override: phase==0 racing;
  camera call (a0=0x80090FEC); `|arrivedTri - g_player_tri| > 15` AND `|camSegY - bikeSegY| < 150 u`;
  throttled every 10th match; prints `camSeg/ bikeSeg/ dy/ camRail%/ bikeRail%/ eyeY/ bikeY/
  wrongRail`. This probe is the canonical signal for any future cross-edge eye-vs-bike logic.
- **Recommendation + open pivots:** keep `anchor = false` (PIVOT-A) as the default until
  empirical evidence contradicts. If the override is ever re-opened, prefer one of:
  - **PIVOT-B (topology):** replace rail-mismatch with a `+0x18` neighbor-hop count test between
    camera's arrived tri and bike's; fire only when neighbors > 4 (true cross, not parallel).
  - **PIVOT-C (eye.Y clamp):** skip the surface-rewrite entirely; at `func_80097F10` exit,
    hard-clamp `eye.Y = clamp(eye.Y, bike.Y - 100, bike.Y + 1500)`.
  - **PIVOT-D (arg1-clamp):** keep the surface-rewrite but ALSO change `arg1` (camera query
    position) to a clamped version (snapped to the bike's triangle plane) before
    `func_800F0600` runs. Eliminates the planar-projection side-effect that arg2/arg3
    substitution alone introduces (arg1-vs-triangle bounds mismatch causing pushout vectors).
- **Surgical scripts kept on disk** for re-application if the override's behavior is ever
  re-opened: `_surgery_inertia_zero.py`, `_surgery_inertia_review_fixes.py`,
  `_surgery_inertia_fix_n_escape.py`, `_surgery_vel_decay.py`, `_surgery_vel_decay_50.py`,
  `_surgery_pivot_a_disable.py`. [dip-hunt] probe stays in source regardless of the override's
  enabled state. (Earlier drafts referenced a separate project-memory note
  `xg2-camera-rail-bug.md`; that file never existed on disk — the reference has been removed here
  and from README.md, RECOMP_FINDINGS.md is now the source of truth.)

**The X-bridge "deadlock" is SELF-INFLICTED by diagnostics (not a game bug):** with `XG2_CAMMAP` (GDI
map thread, 20 fps) or `XG2_OFFROAD` (per-frame `fflush` to `offroad.log`) enabled, the game deadlocks
at the heavy-collision X-bridge — a thread stuck in `osRecvMesg` (counters frozen; the freeze watchdog
in the heartbeat monitor dumps the msg ring + camera/bike state). The GDI draw / disk flush stalls a
thread long enough to trip a cooperative-scheduler message race. **Plain launch (no debug flags) never
freezes.** Log flush is now batched (every 120 frames); a `thread_local` per-walk hop cap (reset in
`xg2_walkgate`, checked in `xg2_f02a4_guard` >3000) was added on a wrong "runaway walk" theory (fired
0×) and kept only as a harmless safety. TODO if the map is needed during play: offload GDI/I-O off the
game-critical thread timing.

---

## 3. Boot / asset-pipeline walls (all FIXED) — history with addresses

The recomp **skips the N64 boot loader** and injects the decompressed code/data image
(`xg2_on_init` in `app/main.cpp` writes `g_image` into RDRAM). That created a cascade of
"uninitialized boot global" walls, all now resolved:

- **Wall #3 p1 — asset decompress from ROM offsets.** Asset decompressors are reached with raw ROM
  offsets. The PI bridge `xg2_pi_rawdma` (replaces `__osEPiRawStartDma func_8008D0A8`) handles DMA'd
  assets; the in-place decoders read ROM directly via `recomp::get_rom()`.
- **Wall #3 p2 — heap-allocation collision (DISPROVEN sub-theories, fixed by p3).** A long crash
  hunt: a "corrupt list container" at `0x8018089C` whose head pointed into mesh data
  (`0x80449DD8`/`0x80449DF4` render-task nodes living inside the track-mesh buffer). Many wrong
  theories (B1-file relocation via `func_8007D8CC`/`func_8007DA18`; an uninitialized boot global
  `0x8004B678`) were chased and **disproven**. The true root was the manual heap (p3): the track-asset
  memcpy overwrote live render nodes because the heap base was wrong. Tooling born here: the
  **guard-page VEH write-watch** (HW debug-reg watch failed with `GetThreadContext` err 31) and the
  `[badcopy]`/`[listins]` instruments.
- **Wall #3 p3 — let the game run its real init.** The whole skip-boot cascade (null heap, null
  vtables) had one root: `xg2_on_init` was *manually* setting a heap at `0x80400000` on a false
  premise. The game **does** set up its own heaps: `func_8004E094`→`func_8004D358` sets the
  boot/menu fallback allocator base **CF8 = 0x801A3000**; race-init `func_80052F5C` calls
  `InitHeap = func_8004D3A8(0x800B55C0, 0x31880)` for the race + `func_80097040` (callback mgr
  `@0x8018D328`). **Fix: deleted the manual heap init → let the game manage its heaps.** Allocator
  map (from IDA hexmips): `func_8004D4A8` = primary bump allocator (`D00`=ptr `@0x80090D00` /
  `D04`=remaining `@0x80090D04`); on overflow falls back to `func_8004D434` = 2nd bump using CF8 up
  to limit `0x803DA400`. **Lesson: prefer running the game's real init over hand-patching globals.**
- **Wall #3 p4 — heap aliasing in the lazy-init.** A remaining race-init resume path skips its own
  `InitHeap`. We lazily init the primary heap to the exact values (`0x800B55C0`, `0x31880`) **only
  when both `D00==0` AND CF8 (`@0x80090CF8`)==0** (the genuine case where the CF8 fallback is also
  dead). Gating on CF8 too prevents aliasing an epoch-1 scheduler node (`PREPEND` on `func_8004D4A8`).
- **Wall #3 p5 — LZSS overshoot clobbers the pool free-block header.** The game's LZSS decompressor
  `func_8005AC70` over-copies up to ~16 bytes on its final back-reference (the match-copy inner loop
  only bounds-checks in the outer loop). Into an exact-fit pool block this zeroes the next free-block
  header → later allocs return handle 0 → NULL deref. **Fix: pad every handle-pool block by `0x20`**
  (`PREPEND` on `func_80063730`: `ctx->r4 += 0x20`) so the bounded overshoot lands in slack. (Inherent
  to the original game code, so real HW overshoots too — the pad is faithful-enough.)
- **Wall #3 p6 — the recompiled LHUF decoder produced garbage.** Replaced wholesale with the C port
  `xg2_lhuf_decode`. **The `d_len[256]` position table MUST be generated programmatically from
  `tools/lhuf_tables.py`** — a hand-typed copy had 240 entries instead of 320 (5×48 vs 5×64) and
  produced 1-byte-shifted output diverging at byte `0x37B`. (LHUF/LZHUF params: N=4096, F=60,
  THRESHOLD=2, N_CHAR=314, T=627, R=626, MAX_FREQ=0x8000, fill=0x00.)
- **Wall #3 p7 — LZSS staging was harmful; removed.** An earlier `xg2_stage_decompress_src` repointed
  the LZSS source into scratch RDRAM, but the decompressor's buffered reader
  (`func_8005AA64`→`func_8005A978`) DMAs the source via the PI bridge treating it as a cartridge
  address — staging made it read the wrong bytes (the B1 bundle decoded to all-zeros). Removed; the
  reader now DMAs from ROM correctly. After this the B1 bundle decodes correctly
  (`00000588 00000598 …`) and the game sets a real VI framebuffer.

### Overlay regions & the LHUF decode skip-list (REVISED 2026-07-07 — see §2.6)
Three RDRAM regions are used for **two purposes at different times** (overlay code first, then
repurposed): `0x80096540` (overlay#1), `0x800B55C0` (overlay#2 → the race primary **heap**),
`0x800E6E40` (overlay#3 → menu string table / handle pool / **race physics code+rodata**, size
`0x85388`). The skip logic now lives in **`xg2_lhuf_gate`** (`app/main.cpp`, called from the
`func_8005B224` PREPEND): it still skips `0x80096540/0x1F080` and `0x800B55C0/0x31880`, but the
**overlay#3 decode `0x800E6E40/0x85388` is ALLOWED by default** — blocking it was the black-race root
cause (§2.6): the race-load re-decode is what installs the physics rodata (`T_FLT_800E6F98` etc.).
`XG2_SKIP_OVL3` restores the old skip for debugging; the gate logs every `SKIP`/`ALLOW`. The remaining
two skips are candidates for the same treatment if heap-related divergence ever surfaces. The codec
dispatcher is `func_80063A3C` (magics `'LZSS'`=0x4C5A5353 → `func_8005AC70`, `'LHUF'`=0x4C485546 →
`func_8005B224`, `'COPY'`=0x434F5059 → `func_8005AB80`).

### Thread architecture (from `osCreateThread` logging in `runtest/stubs.c`)
- **id0** entry `0x8008DE28` arg `0x80096480` — PI/asset manager.
- **id1** entry `0x8004E0F8` — idle.
- **id3** entry `0x8004E21C` — **GAME thread** → main loop `func_8005566C`.
- **id4** entry `0x800541C0` arg `0x8017CCC0` — **game-logic / render thread** (runs race-init
  `func_80052F5C`, then its message loop dispatches the `0x17` render command).
- **id5** entries `0x800602A0` / `0x80070B0C` / `0x800BE068` / `0x800BA414` — loader/worker threads.
- **id9** entry `0x8004E1B8`.

---

## 4. Controller Pak — "no Controller Pak Found" dialog

### 4.1 What it is
At boot, over the legal screen, the game shows **"Warning: no Controller Pak Found. It will not be
possible to save your game. / RETRY / CONTINUE WITHOUT SAVING"** (`pak_00.png`; RETRY is the
highlighted default). It **auto-resolves in attract mode** (the game reaches Select Bike on its own),
so it is **testing-friction, not a race blocker** — but it interrupts manual testing.

### 4.2 Why it's hard to "just emulate" (full diagnosis)
XG2's pak handling is a **tightly-integrated subsystem**, not a few forwardable calls:

- **Detection is inline game code.** The game's own `osContStartQuery` (`func_80087BC8`, recompiled,
  NOT forwarded) and a second query path `func_8008B248` build the joybus query themselves and read
  the raw PIF buffer directly. `func_80087BC8` **skips the whole SI query when `D_8018AD68`==0**
  (controller-init flag) and just re-reads the (stale) PIF buffer `D_8018AD28`. `func_8008B248` loops
  bounded by `D_8018AD69` (controller count) into PIF buffer `D_8018ADB8`.
- **Those game globals are 0** because the game's `osContInit` (`func_80088048`) is **forwarded to
  librecomp** (`osContInit_recomp`), which sets *ultramodern's* state but never the *game's* internal
  libultra globals (`D_8018AD68`/`D_8018AD69`). So the game's own controller/pak queries build
  **empty PIF commands** (`FE` end-marker only) → no response → "no pak". (Input still works because
  it goes through the separate librecomp `osContStartReadData_recomp`/`osContGetReadData_recomp`.)
- **Verified the librecomp status bit IS present** — `__osContGetInitData` writes
  `status=0x01` (pak inserted), `type=0x0005` (controller). The game **ignores it** and trusts its own
  (empty) probe. So reporting a pak via `get_connected_device_info` alone does NOT clear the warning.
- There's also a boot **pak/controller-manager** init `func_8008CF18` (called `@0x8004E160`; creates
  queues + a thread), and **~9 high-level osPfs/save API functions** the game calls directly (found by
  scanning game-code callers of the `0x80088xxx–0x8008Cxxx` region): `func_800884E8` (`@0x80071498`,
  ~7 args = AllocateFile/ReadWrite), `func_8008A288`, `func_8008A994`, `func_8008AD98`,
  `func_8008B088`, `func_8008B5B8`, `func_8008B708`, `func_8008B858`, `func_8008C528`, `func_8008CCE8`,
  `func_8008CEB8`. The low-level pak SI functions (call `__osSiRawStartDma` directly) are
  `func_80088C98`, `func_80089EF8`, `func_8008B248`, `func_8008C788`, `func_8008C898`, `func_8008CA00`.
- librecomp's `osPfs*` are NOT auto-bound to XG2's (XG2's are recompiled game code), so even though
  we implemented them, `osPfsInitPak_recomp` is **never called**.

### 4.3 What's in place now
- **Quick fix (active):** an always-on auto-dismiss in `app/main.cpp::xg2_get_input`. For the first
  ~4.5 s it pulses **DOWN** (move highlight RETRY → CONTINUE WITHOUT SAVING) then **A** (confirm),
  cycling each second so it catches the dialog whenever it appears; afterwards full keyboard control
  resumes. (N64 button bits: A=`0x8000`, B=`0x4000`, Z=`0x2000`, START=`0x1000`, D-Up=`0x0800`,
  D-Down=`0x0400`, D-Left=`0x0200`, D-Right=`0x0100`, L=`0x0020`, R=`0x0010`.)
- **Groundwork for real emulation (kept — correct & harmless):**
  - `N64ModernRuntime/librecomp/src/pak.cpp` now fully **implements the `osPfs*` API** instead of
    returning `PFS_ERR_NOPACK`: `osPfsInitPak` (status=`PFS_INITIALIZED`, fills the OSPfs struct,
    returns 0) + an in-memory 16-file store (`FindFile`/`AllocateFile`/`ReadWriteFile`/`FileState`/
    `NumFiles`/`FreeBlocks`/`DeleteFile`/`Checker`/`RepairId`). Files keyed by company/gameCode/
    gameName/extName; data via `std::vector<uint8_t>`.
  - `ultramodern/include/ultramodern/input.hpp`: `Pak` enum `ControllerPak` uncommented.
  - `app/main.cpp::xg2_device_info` reports `{ Device::Controller, Pak::ControllerPak }` (status bit
    = pak present).

### 4.4 To do it "properly" (also enables saving)
Either **(a)** un-forward `osContInit` and emulate the SI joybus + pak protocol in `xg2_si_rawdma`
(status cmd `0x00`, pak read `0x02`, write `0x03`, with the 5-bit address CRC + 8-bit data CRC, backed
by a formatted 32 KB pak) so the game's own code detects + uses the pak uniformly; or **(b)** identify
and forward all ~9 high-level osPfs functions **and** fake the inline detection (set `D_8018AD68`=1 /
`D_8018AD69`=1 and fill the status response in `D_8018AD28`). Both are multi-step jobs; the quick
auto-dismiss covers day-to-day testing. (`__osSiRawStartDma` ABI: `a0`=dir [OS_WRITE=1/OS_READ=0],
`a1`=PIF RAM buffer in RDRAM; PIF is 64 bytes, command blocks `[tx][rx][cmd]…`, `0xFE`=end,
control byte at offset 63.)

---

## 5. Codecs

- **LZSS** (`tools/lzss.py`; in-game `func_8005AC70`, dispatched by `func_80063A3C` on the `'LZSS'`
  magic): ring buffer 4096, `r` init `0xFEE`, flag byte LSB-first; bit set = literal, bit clear =
  2 bytes `b1,b2` → `off = b1 | ((b2 & 0xF0) << 4)`, `len = (b2 & 0x0F) + 3`. Overshoots the exact
  output size by up to ~16 bytes (see wall #3 p5).
- **LHUF / LZHUF** (`tools/lhuf.py` + `tools/lhuf_tables.py`; in-game `func_8005B224`, replaced by
  C-port `xg2_lhuf_decode`): Okumura adaptive-Huffman + LZSS. N=4096, F=60, THRESHOLD=2, N_CHAR=314,
  T=627, R=626, MAX_FREQ=0x8000, fill=`0x00`. Tables `d_code[256]` / `d_len[256]` (`d_len` =
  32×3, 48×4, 64×5, 48×6, 48×7, 16×8). **Always generate the tables programmatically.** Sources are
  raw cartridge/ROM offsets — **always read from ROM** (see §2.4).
- **COPY** (`'COPY'` magic, `func_8005AB80`): streams its own source — must NOT be staged/repointed.

---

## 6. Memory map & key addresses (at the attract-demo race)

| Thing | Address |
|---|---|
| Recomp `.text` (VRAM) | `0x8004BA20 .. 0x8016C1C4` (1350 funcs) |
| Primary heap base / size (race) | `0x800B55C0` / `0x31880` |
| Primary bump alloc globals | `D00 @0x80090D00` (ptr), `D04 @0x80090D04` (remaining), `CF8 @0x80090CF8` |
| Boot/menu fallback alloc base (CF8 value) | `0x801A3000` (limit `0x803DA400`) |
| Handle-mgr table base / pool | `tableBase @0x801823D0` = `0x80229750`; pool `@0x800E6E40` size `0x85388`, free head `@0x801823DC` |
| Display framebuffers | `0x00000400` and `0x00025C00` (320×240, 16-bit) |
| B1 asset bundle base | `*D_8018D828 = 0x8036E2E0` (LZSS src `0xB511E8`, decompSize `0x6C118`) |
| Race scene-object region | `0x80362xxx .. 0x8036Fxxx` (DLs + vertices + float geometry) |
| Callback manager | `D_8018D328` (`= 0x800DF6F0` after `func_80097040` alloc) |
| Game controller globals | `D_8018AD68` (init flag), `D_8018AD69` (count); PIF bufs `D_8018AD28`, `D_8018ADB8` |
| Camera constant table (cross-validated) | `0x80096590` (in `extracted/full_code.bin` @ file `0x4AB70`) |
| Race-init / id4 thread | `func_80052F5C` (race-init), `func_800541C0` (id4 render thread) |

---

## 7. PJ64 oracle (reusable real-hardware reference)

Project64 Dev 4.0 (`C:\Program Files (x86)\Project64 Dev 4.0`) runs `xg2.z64` perfectly (logos ~30 s,
then an auto-attract race ~75 s, no input). A savestate of that race lets us read real-hardware RDRAM
for diffing:
- Capture: launch with the ROM, wait ~78 s, `SendKeys {F5}`; state lands in `…\Save\…\*.pj.zip`.
- Parse (`scratch_pjparse.py` / `scratch_pjthread.py`): unzip the `.pj`; magic `0xAC3FEF25`,
  `RamSize 0x800000` @file off 4; **RDRAM is byteswapped** (host LE words); locate the RDRAM
  file-offset by searching for `bswap32(extracted/full_code.bin[0:64])` → `rdram_off ≈ 0xA60`; read
  u32 little-endian. Sanity: `R(0x8004BA20) == full_code.bin[0:4]`.
- Findings via the oracle: the recomp's race state **matches** real HW (overlay3 `0x800E6E40`=
  `0x45400000`, tableBase `0x80229750`, bundle `0x8036E2E0`, etc.); and `0x80362xxx` should hold real
  geometry (proving the `0x74` corruption was the LHUF source bug, §2.4).
- PJ64 Dev also exposes a **JS scripting API** (`mem.u32[]`, `events.onexec`, `fs`, `cpu.gpr`) as an
  alternative to savestate parsing for live reads/breakpoints on real-HW execution. (Savestate
  diffing is what we primarily used.)

---

## 8. Tools & Procedures

### 8.1 Toolchain (what we used to build the port)
- **N64Recomp** (`N64Recomp/`) — the static MIPS→C recompiler. Driven by `boot_code.toml`/
  `boot_code.yaml`; emits `RecompOutput/boot_code.c` (+ `funcs.h`, `recomp_overlays.inl`).
- **splat** — N64 disassembler (config `extremeg2.yaml`/`boot_code.yaml`, linker scripts
  `extremeg2.ld`/`bootcode.ld`). Produces the `.s` disassembly in `disasm_full/`
  (`full_code_8004BA20.text.s`) used for all the manual RE in this doc. Runs in **`.venv-splat`**
  (use `.venv-splat/Scripts/python.exe`).
- **`tools/build_elf.py`** — assembles `extracted/full_code.bin` (context.csv funcs + `missing_funcs.txt`)
  into `boot_code.elf` for the recompiler / for IDA decompilation. **Must** use the `.venv-splat` python.
- **ultramodern + librecomp** (`N64ModernRuntime/`) — host runtime (scheduler, message queues,
  VI/SP/DP/SI events, input, libultra `*_recomp` reimplementations).
- **RT64** (`RT64/`, Vulkan-only) — HLE F3DEX2 renderer; built separately to `RT64/build/rt64.a`.
- **CMake + Ninja** — `cd app/build && ninja xg2.exe` (RT64: `cd RT64/build && ninja rt64`). GCC/MinGW.
- **`tools/patch_libultra.py`** — the patch framework (see §8.3); rerun every build.

### 8.2 Reverse-engineering / analysis tools
- **IDA Pro 9.3** (`C:\Program Files\IDA Professional 9.3`, licensed) — full decompiler suite:
  `hexmips` (N64, decompile from `boot_code.elf`) and `hexx64` (PC port `xg2pc.exe`). Headless:
  `set TVHEADLESS=1 && idat.exe -A -S"script.py" -L"log" target` (copy the target to `%TEMP%` first).
  Script pattern: `ida_auto.auto_wait(); ida_hexrays.init_hexrays_plugin(); ida_hexrays.decompile(ea)`.
  `hexmips` output is much cleaner than the recomp C. **Caveat:** IDA sometimes mis-bounds functions
  the recomp coalesced (e.g. `func_800625C0`) — cross-check with `RecompOutput/boot_code.c.orig`.
- **Ghidra headless** (PC port `xg2pc.exe` RE for OpenXG2) — PyGhidra disabled; use Java GhidraScripts
  in an **isolated** scriptPath (the OSGi bundle compiles all `.java` in the dir together, so one bad
  file fails the whole bundle). `JAVA_HOME=tools/jdk/jdk-21.0.11+10`; run via
  `support/analyzeHeadless.bat … -process … -noanalysis -postScript`.
- **Project64 Dev 4.0** (`C:\Program Files (x86)\Project64 Dev 4.0`) — the **execution oracle**: runs
  the ROM correctly, and savestates give us real-hardware RDRAM to diff against (see §7).
- **Python helpers** (`tools/`): `lzss.py`, `lhuf.py`, `lhuf_tables.py` (codecs / table generation),
  `extract.py`/`bin_extract.py`/`bulk_cluster_extract.py` (asset extraction), `cmp_decode.py`/
  `cmp_to_mesh.py`/`pcb_decode.py`/`pcb_tex_export.py` (model/collision decode), `dump_faces.py`,
  `scan_code.py`/`scan_returns.py`/`find_structure.py`/`map_snapshot.py` (disasm scanning),
  `live_analyze.py`/`live_gui.py` (runtime inspection). Oracle parsers: `scratch_pjparse.py`,
  `scratch_pjthread.py`.
- **PowerShell `System.Drawing` window capture** — our screenshot harness (`Start-Process` the exe,
  poll `MainWindowHandle`, `GetClientRect`+`ClientToScreen`+`CopyFromScreen`) to visually confirm
  render progression (`seq_*.png`, `confirm_*.png`, `long_*.png`, `pak_*.png`).

### 8.3 The patch framework (`tools/patch_libultra.py`)
Regenerates `RecompOutput/boot_code.c` from `boot_code.c.orig` each build, applying four kinds of edit
to recompiled functions (keyed by `func_XXXXXXXX`):
- **`MAP`** — forward a recompiled libultra entry to a librecomp/ultramodern bridge (replaces the body
  with a call to `name_recomp`). Used for threads, VI, SI, RSP, PI (see §1).
- **`INSTRUMENT`** — prepend a one-line trace (`xg2_trace`), keep the body. Used to confirm which
  function runs (GAME_THREAD, MAINLOOP, FN52F5C, HEAPINIT, RENDERFN, RI_*, …).
- **`PREPEND`** — inject raw C at the function's opening brace, keep the body. Used for surgical fixups
  the recomp can't express (heap lazy-init, pool `+0x20` pad, LHUF source override + skip, the
  race-init guards, all diag hooks).
- **`REPLACE`** — literal string replace in the generated C (rarely used).
The injected C calls `extern "C"` helpers defined in `app/main.cpp`, declared in a header block the
tool inserts after the first `#include`.

### 8.4 Procedures / techniques (the methods that actually found the bugs)
- **Guard-page write-watch (who writes address X + caller chain).** A Vectored Exception Handler
  (`watch_veh` in `app/main.cpp`) sets the target word's 4 KB page `PAGE_READONLY`, catches the
  faulting write, single-steps to re-arm, logs the value, and **scans the stack for return addresses
  that map into the recomp module** to recover the caller chain. This is how the `0x74` bundle clobber
  was pinned to `func_8005B224` (LHUF) ← … ← race-init. (HW debug-reg watch failed —
  `GetThreadContext` err 31 on the ultramodern game thread — hence the guard-page approach.)
- **Caller stack-scan to identify a leaf.** When frame #0 is a CRT/inlined `memcpy` ("non-recomp"),
  walk the stack for the first address inside `[module_base, +size)` and symbolize it (`name_frame`
  using the recomp section table; module base + `symVA = 0x140000000 + (addr-base)`).
- **PJ64 savestate diffing.** Read real-hardware RDRAM (byteswapped; located by anchoring on
  `bswap32(full_code.bin[0:64])`) and compare to the recomp's memory at the same addresses. This
  confirmed the recomp's race state matches real HW and that `0x80362xxx` should hold real geometry.
- **Offline codec validation.** Decode a suspect ROM region with `tools/lzss.py` / `tools/lhuf.py`
  and compare to what the recomp produced. This proved `ROM[0x18F2E0]` LHUF-decodes to valid object
  data (so the decoder's source selection, not the decoder, was wrong).
- **ROM pattern search to classify garbage.** Searching the ROM for `0x74747474` (0 matches) proved
  "tttt" was a **runtime artifact** (uninitialized RDRAM), not mis-pointed asset data.
- **Instrument-and-run loop.** Add `INSTRUMENT`/`PREPEND` traces → `patch_libultra.py` → `ninja` →
  run via PowerShell → read `run*.log`. Repeat to localize the failing function/return value.
- **Defensive guard to advance the cascade.** When a crash is downstream of corrupt data, add a
  PREPEND guard that skips out-of-range accesses (`xg2_f31c_guard`/`xg2_f4ac_guard`/`xg2_97430_guard`)
  so the game survives further and **reveals the next failure** — used to walk the race-init cascade.
- **Screenshot sequences.** Capture frames over a run to confirm visual progression (legal → logos →
  menus → 3D scenes) and to identify exactly which screen a crash follows.
- **Disasm ↔ recomp cross-check.** Read `disasm_full/*.s` for ground-truth MIPS, but verify function
  bounds against `RecompOutput/boot_code.c.orig` (the recomp coalesces/splits differently than IDA).
- **Call-graph identification of libultra funcs.** Find callers of a known leaf (`__osSiRawStartDma`
  `func_80087C78`) and game-code callers of an address region to classify functions without symbols
  (this is how the cont/pak functions and the ~9 high-level osPfs entries were located).
- **Allocator/global deduction.** Decompile the bump allocators (`func_8004D4A8`/`func_8004D434`/
  `func_8004D3A8`/`func_8004D358`) to recover the heap globals (`D00`/`D04`/`CF8`) and exact
  `InitHeap` args — the basis for the heap lazy-init fix.
- **`LOOKUP_FUNC` context hack for null-vtable / bad-function-pointer crashes.** Redefine
  `recomp.h`'s `LOOKUP_FUNC` to pass `ctx` so `get_function`/`overlays.cpp` can print the registers at
  a failed `jalr` (e.g. recovered `a0=0x801820D8 v0=0` for a null vtable). Needed because host
  backtraces are unreliable when COMDAT/ICF folds the many `return 0` stubs to one address (so
  `name_frame` mis-maps). Temp diag — revert when done.
- **Custom symbolizing crash handler.** `app/main.cpp`'s fault handler prints
  `func_XXXXXXXX +offset` per frame using the recomp section table (module base + `symVA`), plus the
  handle-manager state (`tableBase`/`freeHandle`/`poolHead`) — the primary readout for every crash.

---

## 9. Live diagnostics inventory (REMOVE before any release build)

- `app/main.cpp`: `xg2_lhuf_decode` (now correct, keep), `xg2_f31c_guard`/`xg2_f4ac_guard`/
  `xg2_97430_guard` (defensive race-init guards), `xg2_dbg_d4a8`, the guard-page write-watch
  (`xg2_arm_watch`/`xg2_watch_enable`/`watch_veh`, currently disarmed), `xg2_si_rawdma` (logging
  stripped), the always-on pak auto-dismiss in `xg2_get_input`, plus the older `xg2_dbg_*` set
  (cblist/cbinsert/hresolve/halloc/hinit/dc54/lzss/strtab/lhuf/b1bundle/b1asset/s2s3/heapinit).
- `tools/patch_libultra.py`: `INSTRUMENT` traces (GAME_THREAD/MAINLOOP/GFXINIT/RENDER/FN52F5C/
  HEAPINIT/SERVER/RENDERFN/RACERSETUP/ID4THREAD/RI_*) and the `PREPEND` guard/diag hooks.
- `RT64/src/hle/rt64_present_queue.cpp` (`[rt64present]`) + `rt64_state.cpp` (`[rt64upd]`) prints.
- **Camera/collision debug set (2026-07, §2.7)** in `app/main.cpp`: `xg2_offroad_dbg` (XG2_OFFROAD,
  per-frame `offroad.log`), `xg2_cammap_thread` (XG2_CAMMAP, GDI route-map window), the camera-query
  capture in `xg2_collhit` (`camquery.log`, `g_player_tri`/`g_player_triflag`/`g_bike_s2/s3/s4`),
  `xg2_walkgate`/`xg2_walkhop` (walk-hop trace), the freeze watchdog in the heartbeat monitor, the
  `[side]`/`[walkq]`/`[mesh]`/`[segrecords]` dumps, and `g_fec_seg`/`g_bd10_seg`/`g_anchor_fired`
  probe globals. ⚠️ CAMMAP + OFFROAD can deadlock the X-bridge — see §2.7.
- **KEEP (real fixes):** `xg2_camanchor` surface-arg override (once finished/default-on),
  `xg2_lhuf_gate`, the `thread_local g_walk_hops` per-walk cap (harmless safety), START key mapping,
  the `viFb` origin-fallback / framerate fix, the pool `+0x20` pad, the heap lazy-init, and the RT64
  DL-pointer/budget guard in `rt64_interpreter.cpp`.
- PJ64 oracle scripts (`tools/pj64/`): `xg2_walk.js`, `xg2_cam.js`, `xg2_hud.js`.

---

## 10. Remaining work (prioritized)

1. **Camera exit-dip resolution (§2.7):** the override is currently hard-disabled
   (`anchor = false`, PIVOT-A — `_surgery_pivot_a_disable.py`), and the always-on `[dip-hunt]`
   probe in `xg2_collhit` confirms: in the most-recent A/B run, eye tracks correctly (340 u offset
   from bike) and no cross-edge `eyeY < bikeY` pattern persists. **If a real exit dip ever
   recurs**, prefer **PIVOT-B** (topology: +0x18 neighbor hops > 4 ⇒ override fires), **PIVOT-C**
   (eye.Y clamp in `func_80097F10`), or **PIVOT-D** (also clamp arg1 to lie inside the bike
   triangle). The arg2/arg3-substitution override carries a known planar-projection side-effect
   that any velocity-modification layer cannot undo (eye-spring `want` is poisoned upstream).
2. **HUD (mode-6 gap):** lap/pos/timer HUD table (`func_8010AAC8` → `[0x80168FAC]`) only builds in
   game mode 0xE; our Extreme Contest race is mode 6 → HUD pass skipped (`xg2_10a2bc_guard`). Real HW
   shows a HUD in mode 6; find that init path. Oracle `tools/pj64/xg2_hud.js` written, not yet diffed.
3. **Make diagnostics freeze-safe (§2.7):** `XG2_CAMMAP`/`XG2_OFFROAD` can deadlock the X-bridge
   (GDI/I-O stalling a thread → scheduler race). Offload drawing/logging off the game-critical timing
   so debug tooling can run during play.
4. **Audio:** RSP audio tasks submitted (60/s) but not rendered — no sound. Audio ucode HLE (or
   librecomp audio path) + host output.
5. **Race-start DL without terminator (low prio):** one GO display list runs to RDRAM end; the
   `[rt64-guard]` terminates it harmlessly (§2.6). Understand why it lacks `G_ENDDL` if artifacts appear.
6. **Controller Pak (optional):** full SI joybus + pak emulation (§4.4) → dialog removed + saving.
7. **Cleanup:** strip all diagnostics (§9) before release; keep the real fixes (overlay#3 gate, RT64
   DL guard, pool pad, START map, LHUF decoder/gate, framebuffer-origin fix, and — once done —
   `xg2_camanchor`). **Gotchas:** RT64 builds separately (`ninja -C RT64/build` THEN `app/build`);
   watch for out-of-workflow edits to `app/main.cpp` (a broken `xg2_flycam`/`FAR` edit once linked a
   stale object — check `main.cpp.obj` mtime when behavior contradicts source).

---

## 11. Related RE (OpenXG2 clean-room engine — separate effort, summarized)

These were reverse-engineered from the PC port `xg2pc.exe` and cross-validated against the N64 ROM;
they feed the separate OpenXG2 engine, not the recomp:
- **Camera** (`xg2-camera-re`): chase-cam struct/constants at `0x80096590` (N64) — value-for-value
  identical to the PC port; mode-0 chase = distance-back/lift/spring constants, confirmed 1:1.
- **Physics** (`xg2-camera-re`): per-frame bike dispatcher constant block matches between PC and N64
  (`~0x800E7138`); throttle accumulator + steer cubic + momentum-based thrust model.
- **Collision** (`xg2-collision-mesh`): two representations — the 0x38-byte ribbon centerline (follow/
  laps) and the **12-byte triangle sweep mesh** (the real drivable surface/walls). Full offline decode
  pipeline mapped (`FUN_00477dc7` loader, nested LZHUF geometry stream, opcode interpreter); runtime
  dump from the recomp is the chosen path once a race is reachable.
- **Bike models** (`xg2-bike-cmp`): `Bike*.cmp` LZSS layout fully solved — F3DEX1 verts (BE coords,
  s16 UVs, normals) + embedded CI8 textures via custom opcodes `0xac`(palette)/`0xae`(tex w,h);
  command words little-endian, coords big-endian; renders correctly textured + lit.

## False function splits (2026-12-05)

The symbol list behind `boot_code.c` has function labels that came from data words disassembled as
`bltzal`/`bgezal` (for example `func_800975AC`). Each one cut a real function short: branches past the
cut landed on a label at the top of the wrong function, a `jr $ra` delay slot could end up in the next
function, and code after the cut only ran by falling off the end.

- The object render pass `func_800974CC` (pickups, shots, explosions, the start gantry) had been put on
  the ignored list because of its split, so none of those objects drew. Its draw callback
  `0x800EB768` was reached only through a pointer and had no recompiled body at all.
- The Customize screen's name entry (`func_800DFEFC`) was also on the ignored list, so A on
  "Enter Name" did nothing.
- `0x800EABCC`, a callback that a later contest track (reported on the third) calls through a
  pointer, sat right after the two-instruction no-op callback `0x800EABC4` (`jr $ra; nop`), and the
  symbol list gave that no-op 0x420 bytes, so `0x800EABCC` had no entry and the game quit with
  "Failed to find function at 0x800EABCC". On macOS the quit then shows up as a renderer abort
  ("mutex lock failed: Invalid argument"), because the exit destroys statics the render thread still
  uses. A scan of every `%lo()` address reference that lands right after a `jr $ra` inside a
  function found no other such case in the main code.
- `0x800AC56C`, `0x800EFCC8` and `0x800F2C30` had also been put on the ignored list only because of
  their false splits, so they were empty stubs. `0x800EFCC8` is one handler of the object-command
  parser at `0x800971A4`, which advances by the size the handler returns (0x18); the stub returned
  whatever was in `$v0`. Reported in play before the fix: pickups collected without being drawn, or
  vanishing just before the bike reached them, and weapons on the bike flickering out.
- `tools/merge_split_funcs.py` rebuilds the code image from `disasm_full`, drops the false labels and
  recompiles the affected functions whole into `RecompOutput/merged_funcs.c`; `tools/patch_libultra.py`
  splices them over the split bodies before applying its hooks. Rerun both after any N64Recomp regen.
  This replaced the earlier fall-through APPEND on `func_800F1B64` and the stack-restore REPLACE in
  `func_800BD958`.
- Found by checking which labels have no `jal`/`j` caller and do not follow a `jr $ra`. Labels inside
  data regions were left alone. The remaining false splits sit in ignored functions
  (`func_800AC56C`, `func_800EFCC8`, `func_800F2C30`), which are still empty stubs.
