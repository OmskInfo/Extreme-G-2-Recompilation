# OpenXG2 — Extreme-G 2 (N64) Native PC Port

A native Windows port of **Extreme-G 2** (Acclaim/Probe, 1998) built with
[N64Recomp](https://github.com/N64Recomp/N64Recomp) static recompilation and the
[RT64](https://github.com/rt64/rt64) HLE renderer (Vulkan). No emulator: the game's MIPS code is
recompiled to C and runs natively; RT64 interprets the game's own F3DEX2 display lists on the GPU.

> **Status (2026-07-07): THE RACE IS PLAYABLE.** Boot → legal/logos → menus → bike select → track
> load → start-line fly-around → countdown → **live, drivable race** at the game's native 30 fps,
> fully textured, chase camera working, collision/physics 1:1-verified against real hardware.
> No audio yet. Graphics polish is the current frontier.

| Race start (GO gate) | Out on Aquanor Harbour |
|---|---|
| ![Race start](docs/screenshots/race-go.png) | ![Harbour](docs/screenshots/race-harbour.png) |

**Legal / clean-room:** this repo contains no Acclaim assets. You must supply your own game dump
(`xg2.z64` / `Extreme-G XG2 (USA).n64`) in the working directory. All reverse engineering here was
done for interoperability.

---

## 1. Current state

| Area | State |
|---|---|
| Boot chain (legal → logos → menus) | ✅ Fully rendering (animated 3D logos, garage, bike select) |
| Track loading (Aquanor Harbour tested) | ✅ Loads, decompresses, renders |
| Live race | ✅ Starts, renders, **drivable**; 30 fps (native rate); FPS counter in title bar |
| Physics / collision | ✅ 1:1 with real hardware (collision walk converges in 2 hops, same as PJ64) |
| Keyboard controls | ✅ Full mapping incl. START (Enter/Space) — see Run section |
| Framerate | ✅ True 30 fps presented (double-buffer fix); title bar shows game fps + display Hz |
| Chase camera | 🔶 Tracks the bike; per the §2.7 admission below, the `XG2_CAMANCHOR` rail-id-mismatch surface rewrite is **currently hard-disabled** (`anchor = false`, PIVOT-A in `app/main.cpp`) — A/B smoke tests show eye tracking is correct WITHOUT the override, suggesting the override was either over-trying or its side-effects (planar projection from arg2/arg3 substitution with arg1 untouched) outweighed its dip-fix value. The env-var remains **default OFF**, opt-in for bisective tests. See §4 step 18 + RECOMP_FINDINGS.md §2.7 for the architectural dive and pivots. |
| HUD (lap/pos/timer) | 🔶 Not drawn — our race runs in game **mode 6** (Extreme Contest) but the HUD object table only builds in mode 0xE; needs the mode-6 HUD-init path (PJ64 oracle `tools/pj64/xg2_hud.js` written, not yet diffed) |
| Audio | ❌ RSP audio tasks submitted (60/s) but not rendered to a device |
| Graphics effects polish | 🔶 Fades, transparency, lighting vs console reference — not yet audited |
| Controller Pak (saving) | 🔶 Boot dialog auto-dismissed; real pak emulation scoped (librecomp `osPfs*` groundwork done) |
| AI racers / full grid | 🔶 Single racer verified; grid behavior not yet validated |

Full engineering log with every address and dead end: **[RECOMP_FINDINGS.md](RECOMP_FINDINGS.md)**.
The chase-camera status, env-var interactions, and architectural pivots are documented in RECOMP_FINDINGS.md §2.7.

---

## 2. Build & run

### Prerequisites
- MinGW-w64 g++ + ninja, CMake
- Vulkan-capable GPU (tested: RTX 3060)
- Python venv at `.venv-splat/` (splat/m2c tooling)
- Your own ROM dump in the repo root

### Build (three steps — order matters)
```bash
# 1. Regenerate the patched recompiled code (applies MAP/INSTRUMENT/PREPEND dicts)
.venv-splat/Scripts/python.exe tools/patch_libultra.py

# 2. If you touched RT64 sources: rebuild its static lib FIRST
ninja -C RT64/build          # app/build links RT64/build/rt64.a and does NOT track RT64 sources!

# 3. Build + install the game
ninja -C app/build
cp app/build/xg2.exe .       # (+ app/build/*.dll on first setup)
```

> ⚠️ **Gotcha #1:** `app/build` silently links a **stale** `rt64.a` if you forget step 2 — your RT64
> change "does nothing".
> ⚠️ **Gotcha #2:** if behavior contradicts the code you just wrote, check `main.cpp.obj`'s mtime.
> A broken edit can sit uncompiled while ninja keeps linking the old object ("green" builds that
> aren't). This happened once with an uncompilable `xg2_flycam` edit (`FAR` collides with a
> windows.h macro).

### Run
```powershell
cd C:\Users\pi\game
Start-Process .\xg2.exe      # plain launch = the supported configuration (or double-click launch.bat)
```
- ~1 in 3 launches dies instantly during Vulkan init (transient) — just relaunch.
- Prefer `Start-Process`; rapid back-to-back launches from bash can fail with exit 127 (GPU re-init churn).
- **Click the game window so it has focus before pressing keys.**

**Keyboard controls:** `Enter`/`Space` = START · `X` = A · `Z`/`C` = B · `Shift` = Z ·
`Q`/`E` = L/R · Arrows = D-pad · `WASD` = analog stick · `IJKL` = C-buttons.

### Debug environment flags (all optional, all default OFF)
> ⚠️ **The heavy diagnostics can cause the game to deadlock at the X-bridge.** `XG2_CAMMAP` (GDI map
> window) and `XG2_OFFROAD` (per-frame logging) stall a thread at the heavy-collision crossover and
> trip a cooperative-scheduler race → freeze. This is **not a real game bug** — a plain launch (no
> debug flags) plays through fine. Use these only for debugging, and expect the freeze.

| Flag | Effect |
|---|---|
| `XG2_CAMANCHOR=1` | **Camera-rail fix** (surface-arg override) — when the camera's resolved segment is physically far from its query OR its rail-id mismatches the bike's, rewrite arg2/arg3/arg4 to the **bike's real 3-segment surface triangle**. Currently **hard-disabled by default** (`anchor = false` in `xg2_collhit`); setting this env-var no-ops the override (so the flag exists for bisective testing but no longer changes behavior). For users who want the old behavior, edit `app/main.cpp` and rebuild. |
| `XG2_CAMANCHOR2=1` | Velocity-retard fallback for `XG2_CAMANCHOR` (idle the chase-cam eye-spring). Multiplies chase-cam velocity by 0.5 every override fire to settle the spring toward the bike. Iterated 0.0 (full zero) → 0.25 (under-damped) → 0.5 (best so far). Currently no behavioral effect (override hard-disabled). **Was FOUND to over-correct**: at any non-zero coefficient, the eye-spring on sustained cross-edges either lagged the bike or overshot 20,000u. Diagnosis: the surface-rewrite itself (arg2/arg3 substitution while arg1 is untouched) causes planar projection in func_800F0600 that poisons the chase-cam `want` upstream of any velocity handling. Use PIVOT-B (topology) or PIVOT-C (Y-clamp) instead. |
| `XG2_CAMANCHOR2_YONLY=1` | When `XG2_CAMANCHOR2` is also set: bisective knob to decay only the Y axis (`vel.y *= 0.5`, `vel.x,z` untouched). Default: XYZ. No behavioral effect when override is hard-disabled. |
| `XG2_CAMMAP=1` | Top-down route-line **debug map** window (green=bike seg, red=camera seg + line). ⚠️ can trigger the X-bridge freeze. |
| `XG2_OFFROAD=1` | Continuous per-frame camera/collision log → `offroad.log`. ⚠️ can trigger the freeze. |
| `XG2_AUTONAV=1` / `XG2_AUTOPRESS=1` | Auto-navigate menus into the first Extreme Contest race (testing). AUTOPRESS injects START+A (+ menu-pin, in-race START-suppress). |
| `XG2_SHOT=1` | Periodic `shot_NNN.bmp` screenshots |
| `XG2_COLLDBG=1` | Collision-walk trace: per-query args `[Q..]`, side-test math `[side]`, hop log `[walk]` |
| `XG2_EXECTRACE=1` | `[exec]` 1:1 call trace of the race chain (mirrors the PJ64 script) |
| `XG2_FORCE=1` | Re-enable the old parked-pose force hacks (debugging only — they fight healthy physics) |
| `XG2_SKIP_OVL3=1` | Restore the old overlay#3 decode skip (reproduces the black race, debugging only) |
| `XG2_FLYCAM=1` | Host free-fly camera (WASD + mouse RMB, E/Q up/down, Shift fast) |
| `XG2_DLHIST=1` | Per-frame display-list histogram (expensive; diagnosing what's submitted) |
| `XG2_HIRATE=1` | RT64 Display-rate presentation experiment (causes ghosting; off = clean 30 fps) |

---

## 3. Repository layout

```
app/main.cpp            XG2 glue: LHUF decoder C-port, PI DMA bridge, input, crash handler,
                        all diagnostics/guards (env-gated xg2_* hooks), heartbeat monitor
app/rt64_render.cpp     RT64 RendererContext: send_dl / update_screen, double-buffer fix, FPS counter
tools/patch_libultra.py THE central patch tool: regenerates RecompOutput/boot_code.c applying
                        MAP (forward to librecomp), INSTRUMENT (trace), PREPEND (inject C at entry)
RecompOutput/           boot_code.c (1350 recompiled funcs) — regenerated, do not hand-edit
N64ModernRuntime/       librecomp + ultramodern host runtime (threads, events, VI/SP/SI)
RT64/                   the renderer; builds separately to RT64/build/rt64.a
  src/hle/rt64_interpreter.cpp   + our runaway-DL guard (bound + command budget)
runtest/stubs.c         stubs for libultra HW leaves with no recomp body
disasm_full/            splat disassembly of the whole .text (ground truth MIPS)
tools/decomp.sh         m2c decompile any function ("readable C" from the disasm)
tools/m2c_jtbl.py       m2c for jump-table (switch) functions
tools/lhuf.py, lzss.py  offline codec ports for validating decodes against ROM
tools/bike_re/          Bike*.cmp model format RE scripts (fully solved: verts/UVs/normals/CI8 textures)
tools/pj64/xg2_walk.js  PJ64 oracle script: racer collision walk + mesh dump on real hardware
tools/mupen_oracle/     mupen64plus-based oracle experiments (audio/handle-pool dump plugin + lua)
docs/screenshots/       milestone captures used in this README
launch.bat              double-click launcher (runs xg2.exe, logs to run.log)
RECOMP_FINDINGS.md      the full engineering log (every wall, address, method, dead end)
```
Root also holds the recomp/splat build config (`boot_code.toml/.yaml/.elf`, `bootcode.ld`,
`extremeg2.*`, `*_funcs.txt`, `symbol_addrs.txt`, …) — these are referenced by `boot_code.yaml` and
`tools/build_elf.py` and must stay in the root. ROMs (`xg2.z64` / `.n64`) and the runtime DLLs stay
in the root too (the game loads via relative paths).

---

## 4. The journey — every wall between "black screen" and "drivable race"

Chronological summary. Each item is detailed with addresses in [RECOMP_FINDINGS.md](RECOMP_FINDINGS.md).

### Phase A — Boot (all fixed)
1. **Skip-boot cascade.** The recomp injects the decompressed image instead of running the N64 boot
   loader; every "uninitialized boot global" crash traced back to that. Core lesson: **let the game
   run its real init** — deleting our manual heap setup (a false premise) and letting the game's own
   allocators (`CF8=0x801A3000` boot, `InitHeap(0x800B55C0,0x31880)` race) run fixed a whole family
   of crashes.
2. **PI/DMA bridge.** All asset DMA funnels through one choke point (`__osEPiRawStartDma` →
   `xg2_pi_rawdma`), so the game's own PI-manager flow completes for every load.
3. **LZSS overshoot.** The game's own decompressor over-copies ~16 bytes on its final back-reference;
   into an exact-fit pool block that kills the next free-block header. Fixed with a +0x20 pool pad
   (`func_80063730`) — **load-bearing; a later "purity" removal broke race start and was reverted.**
4. **The recompiled LHUF decoder produced garbage** → replaced with a faithful C port
   (`xg2_lhuf_decode`). Table gotcha: `d_len[256]` must be generated (`tools/lhuf_tables.py`) — a
   hand-typed copy was 1 byte short and shifted all output.
5. **LHUF source selection.** The decoder's old heuristic (`offset<8MB → read RDRAM`) decoded
   uninitialized memory over the race scene (`0x74747474` garbage). Every LHUF source is a raw ROM
   offset → **always read ROM**.

### Phase B — Rendering (all fixed)
6. **The render wall.** VI framebuffer registration (osViSwapBuffer/osViSetMode bridged, args
   `0x400`/`0x25C00` are the two color buffers) + RT64 present wiring → first real pixels.
7. **Framerate "feels like 15".** The game double-buffers between `0x400` and `0x25C00`;
   `update_screen` treated `0x400` as garbage and substituted the other buffer — **discarding half of
   all frames**. Presenting `0x400` as-is restored true 30 fps (the game's native rate — verified
   against PJ64: 30 gfx + 60 audio RSP tasks/s). Swap-based FPS counter added to the title bar.

### Phase C — The black race (the big one)
8. **Symptom:** race reaches rendering but draws black; racer position → NaN on the first physics frames.
9. **Method:** 1:1 execution trace of the whole "menu → race" chain on real hardware (Project64 dev
   build + JS API, interpreter core) vs our port (`XG2_EXECTRACE`). **Every call and argument matched
   byte-for-byte** — so the divergence had to be DATA, not code.
10. **Walk-hop tracer:** our collision walk marched through triangles 0→1→2→…→428 sequentially and
    never stopped (real game: 2 hops). Replicating the side-test math inside a hook disagreed with
    the actual behavior — the one input not replicated was the culprit: the **normal-scale constant
    `T_FLT_800E6F98` read 7.4e-42 (garbage) instead of 1/4096.**
11. **Root cause:** that constant lives in **overlay#3** (`0x800E6E40`, size `0x85388`) — a region the
    game time-multiplexes (menu string table ↔ race physics code+rodata). The game re-decodes the
    physics overlay at race load; **our own LHUF skip-list was blocking exactly that decode** (a
    stale protection from the broken-decoder era). Race physics was reading menu string-table bytes
    as math constants.
12. **Fix:** `xg2_lhuf_gate` allows the overlay#3 decode (default ON). Verified: constants land at
    race load, collision walk converges in 2 hops (identical to PJ64), zero NaN frames, bike starts
    at the true start-line position, race renders and plays.

### Phase D — Race-GO crash + the "loading flash" regressions (all fixed)
13. **Crash at GO:** RT64's DL interpreter followed a garbage pointer from a race-start display list
    (real N64 just fetches junk; RT64 host-faulted). Fixed in `rt64_interpreter.cpp`: bound the DL
    pointer to the **host allocation (512 MB — not the console 8 MB!** this port keeps data above
    8 MB, e.g. decompress scratch `0x80800000`) **plus a 4M-command budget** (a runaway list NOP-walking
    zeroed memory otherwise costs seconds per frame → "5 fps, black").
14. **"Race never starts" (the loading-screen flash):** our own **default-ON band-aids**
    (`xg2_force_racer`, `xg2_camfix` — parked-pose forces from the broken-physics era) were pinning
    the now-healthy bike in place every frame. Flipped to opt-in (`XG2_FORCE=1`). Found by a
    **control run**: replaying the known-good session's exact env flags on the current binary →
    played fine → the flags, not the code.
15. **Final verification:** pure default launch → GO gate on screen, 30 fps, 0 crashes, 0 guard hits,
    clean 75 s runs. Drivable.

### Phase E — Controls + in-race polish (2026-07)
16. **"No controls past the pak":** START was **never mapped** to the keyboard (only A/B/Z/L/R/D-pad/
    C-buttons). The old always-on auto-press was silently supplying START, masking the gap; once
    auto-press was made opt-in, the missing mapping surfaced. **Fixed:** `Enter`/`Space` = START.
17. **Random intermittent crash:** a leftover black-race-era "nanhunt" routine in the heartbeat
    **monitor thread** was zeroing NaN fields in the bike struct while the physics thread wrote it —
    a data race. **Removed** (monitor diagnostics are read-only now).
18. **Camera dips under the track at parallel-rail seams** (X-bridge, shortcut — *right lane only*):
    the chase camera runs its **own** collision walk on the route ribbon; where the track crosses
    over itself the walk latches onto the wrong (far/overhead or cross-edge) route segment, so the
    eye anchors below the track. Mesh + bike collision are 1:1 correct — it's specifically the
    camera's independent walk. **Mostly fixed** (`XG2_CAMANCHOR`): when the camera's resolved segment
    is physically far from its query point, force its surface computation to use the **bike's real
    3-segment triangle**. Debug map (`XG2_CAMMAP`) built to see it live. **Residual:** still dips at
    the X-bridge *exit* (camera flickers to the ribbon's cross-edge at a similar height) — open.
19. **The X-bridge "deadlock" was self-inflicted:** the debug map's GDI drawing + per-frame log flush
    stalled a thread at the heavy-collision crossover and tripped a cooperative-scheduler message
    race. Plain launch (no diagnostics) never freezes. Log flush is now batched; diagnostics stay
    opt-in and are documented as freeze-prone.

---

## 5. The debugging playbook (what actually worked)

These are the reusable methods that cracked the hard bugs — keep using them:

- **PJ64 as ground-truth oracle.** Project64 dev build's JS API (`events.onexec`, `mem.getblock`,
  interpreter core) scripts real-hardware behavior: execution traces, memory dumps, watchpoints.
  When our port and PJ64 are given the same inputs, any divergence IS the bug. Scripts live in the
  `tools/pj64/` (`xg2_walk.js`).
- **1:1 execution tracing.** Hook the same functions on both sides, print args, diff. If the call
  sequence matches byte-for-byte, stop suspecting code — **suspect data**.
- **Replicate the math inside a hook.** Recompute what a function *should* return from the same
  memory it reads. When your replica disagrees with observed behavior, the input you *didn't*
  replicate is the culprit (this found the corrupt physics constant).
- **Lifecycle + writer watches.** For a corrupt address: log its value every heartbeat (when does it
  change?) and instrument every writer path (who wrote it / who *should* have). This convicted the
  skip-list in one run.
- **Control runs / env bisection.** Re-run the exact configuration of the last known-good session on
  the current binary before blaming new code.
- **Guard-page VEH write-watch** (`app/main.cpp watch_veh`): who writes address X, with caller chain,
  when HW debug registers fail on ultramodern threads.
- **Offline codec validation:** decode suspect ROM regions with `tools/lhuf.py`/`lzss.py` and diff
  against what the runtime produced.
- **Custom symbolizing crash handler** (in `app/main.cpp`): prints `func_XXXXXXXX+off` frames via the
  recomp section table + handle-pool state on every fault. Combine with `nm --demangle` /
  `addr2line -e app/build/xg2.exe` (image base `0x140000000`) for host-side frames.
- **Defensive guards to walk a cascade:** when a crash is downstream of bad data, skip out-of-range
  accesses and let the game *reveal the next failure* instead of stopping at the first.
- **Prefer the game's own init over hand-patching** — nearly every hand-forced global eventually
  fought the real flow and had to be removed (manual heap, parked-pose forces, decode skips).

---

## 6. Key technical reference (short form)

- **Race chain (1:1 verified):** `func_800C9704` (menu) → `func_800DE4B0` (config) → `func_800DEE78`
  (championship) → `func_8005FF44` (launch) → `func_80052F5C` (init) → `func_800521BC` (track load)
  → `func_800503F8` (asset DMAs).
- **Collision:** `func_800F1604` per-frame surface query (triangle walk); `func_800F035C` side test
  (normal shorts × `T_FLT_800E6F98`=1/4096); `func_80057B74` cross product; `func_800F0600` surface
  computation. Mesh via `D_8017CCB8→+8→+0x38`, stride 0x38, int vertices, `+0x50` fwd / prev`+0x18`
  back links.
- **Key structs:** racer bike `0x80170880` (pos floats +0/4/8; collision state +0x3B0), camera
  `0x80090EA0` (mode +0x1DC), race phase `0x80181E48`.
- **Overlays (time-multiplexed regions):** #1 `0x80096540/0x1F080`, #2 `0x800B55C0/0x31880` (race
  heap), #3 `0x800E6E40/0x85388` (menu strings ↔ race physics rodata — the black-race region).
- **Codec dispatch** `func_80063A3C`: `'LZSS'`→`func_8005AC70`, `'LHUF'`→`func_8005B224` (bridged to
  our C port), `'COPY'`→`func_8005AB80`.
- **30 fps is native.** The game runs 30 gfx + 60 audio RSP tasks/s on real hardware too. A future
  high-FPS mode is a *mod*, not a fidelity fix.

---

## 7. Roadmap / open issues (prioritized)

1. **Camera exit-dip** *(in progress)*: finish the parallel-rail camera fix — the X-bridge *exit*
   still dips (camera flickers to the ribbon's cross-edge at a similar height, so the height rule
   misses it). **STATUS (2026-07-08): override hard-disabled** (`anchor = false`, PIVOT-A; see
   RECOMP_FINDINGS.md §2.7 for the full iteration log of PIVOT-A/B/C/D pivots). Note: the eye math is
   `eye = target + dist·normalize(surface-offset)`, so a wrong-edge surface sinks the eye — the
   current architecture avoids that sink entirely by not invoking the surface-rewrite.
2. **HUD** *(mode-6 gap)*: the lap/pos/timer HUD object table (`func_8010AAC8` → `[0x80168FAC]`) only
   builds in game mode 0xE; our Extreme Contest race runs in **mode 6** so the HUD pass is skipped
   (`xg2_10a2bc_guard`). Real HW shows a HUD in mode 6 → find the mode-6 init path. Oracle
   `tools/pj64/xg2_hud.js` written but not yet run/diffed.
3. **Make the diagnostics freeze-safe** so the debug map/logging can run during play without tripping
   the X-bridge scheduler race (batch/offload GDI + I/O off the game-critical timing).
4. **Graphics & effects to near-perfect**: compare scenes against console captures — fades,
   transparency/blending, lighting, particles, draw distance.
5. **Audio**: render the RSP audio tasks (audio ucode HLE or librecomp audio path) + host output.
6. **Full race validation**: AI grid, laps, weapons, wall collisions across all tracks.
7. **Controller Pak**: real SI joybus + pak emulation → saving.
8. **Release hygiene**: strip all `xg2_*` diagnostics and guards ([RECOMP_FINDINGS.md §9](RECOMP_FINDINGS.md));
   keep only the real fixes. Current real fixes to keep: overlay#3 gate, RT64 DL guard, pool pad,
   START mapping, `xg2_lhuf_decode`, `xg2_lhuf_gate`, the framebuffer-origin/framerate fix, and
   (once finished + default-on) `xg2_camanchor`.

### Known "don't do this" list (hard-won)
- **Don't collapse the collision triangle** (set all 3 segment args equal) → zero-area → normal=0 →
  NaN → black 3D scene. Use the bike's 3 *distinct* segments.
- **Don't copy the full camera collision state** (0x88 bytes) → clobbers adjacent camera fields →
  "random collisions". Only touch what's needed.
- **RT64 is a separate library** — edit `RT64/src` → `ninja -C RT64/build` **then** `ninja -C app/build`;
  the app build alone silently links a stale `rt64.a`.
- **Heavy diagnostics (`XG2_CAMMAP`/`XG2_OFFROAD`) can deadlock the X-bridge** — not a real bug.
- **Watch for out-of-workflow edits** to `app/main.cpp` (a broken `xg2_flycam`/`FAR` edit once linked
  a stale object) — check `main.cpp.obj` mtime when behavior contradicts the source.
