# Plan: ROM-Free OpenXG2 Runtime

> **For the implementation agent:** follow this plan task by task. Preserve unrelated user changes in the dirty worktree. Do not claim ROM-free runtime until the no-ROM test has passed.

## Goal

Make the N64 recomp capable of running from a user-created extracted asset cache instead of reading `xg2.z64` at runtime. The ROM remains a development/extraction input only. The first deliverable is an auditable inventory and a cache-backed boot path; the final gate is moving the ROM away and reaching the same boot/race behavior with no cartridge fallback.

## Scope and boundaries

- Scope is the N64 recomp under `C:\Users\pi\game\app`, `C:\Users\pi\game\N64ModernRuntime`, `C:\Users\pi\game\RecompOutput`, and supporting tools.
- Do not modify `OpenXG2-PC`, `OpenXG2-ModLab`, `custom_engine`, RT64 behavior, gameplay logic, or user-owned extracted assets except through the new cache tool.
- Do not distribute or commit proprietary ROM/asset data.
- Preserve the current ROM-backed mode unchanged until cache parity is proven.
- No guessed asset ranges: every cache range must have a source citation, requested length, or an explicit unresolved report.

## Current known access points

1. `app/main.cpp`: boot-segment data copied from ROM `0x1000..0x1620`.
2. `app/main.cpp`: `xg2_lhuf_decode` uses a ROM offset and currently exposes the remainder of the ROM as the compressed input.
3. `app/main.cpp`: `xg2_stage_decompress_src` copies a ROM suffix into scratch RDRAM for the recompiled decoder.
4. `app/main.cpp`: `xg2_dbg_b1` performs diagnostic-only ROM inspection.
5. `N64ModernRuntime/librecomp/src/pi.cpp`: PI DMA/PIO reads directly from the runtime ROM vector.
6. `N64ModernRuntime/librecomp/src/mods.cpp`: mod ROM validation/decompression/patching uses `get_rom()` and must be disabled or explicitly rejected in cache/no-ROM mode unless a future cache-aware mod contract is added.

## Execution tasks

### 1. Build the static access inventory

Create `tools/scan_rom_accesses.py` using only the Python standard library. It scans the N64 recomp source roots while excluding build trees, backups, third-party libraries, and unrelated projects. Report:

- `recomp::get_rom`, `set_rom_contents`, `is_rom_loaded`, `do_rom_read`, and `do_rom_pio` references.
- raw ROM loads (`xg2.z64`, `stored_filename`, `read_all`/`read_file` at ROM load sites).
- address arithmetic using `rom_base`, physical offsets, and direct `romspan[...]` reads.
- whether each site is runtime-critical, diagnostics-only, tooling-only, or unresolved.

Write the deterministic report to `analysis/rom_access_inventory.json` and the human review to `docs/superpowers/progress/2026-08-21-rom-access-audit.md`. Add a `--check` mode that fails if the committed inventory is stale or if a new runtime ROM access appears without a classification. Verify it with Python directly; do not require pytest.

### 2. Define a versioned extracted-cache contract

Add `app/asset_source.h` and `app/asset_source.cpp` with a small `xg2::AssetSource` abstraction. It must support:

- `Rom` mode for the current development path.
- `Cache` mode backed by a manifest and individually hashed range files.
- `NoRom` mode, which rejects all ROM fallback and reports the first missing range.

The manifest format is `openxg2.rom-asset-cache.v1` and contains the supported ROM hash, source metadata, range offset/length/path/SHA-256/purpose, and generator version. The provider must validate bounds, duplicate/overlapping ranges, file lengths, hashes, and supported ROM hash before serving data. Use exact ranges, not a single renamed ROM file. Provide APIs for exact reads and contiguous suffix reads because LHUF currently consumes a source suffix.

### 3. Add the cache builder and inspection tools

Create `tools/build_rom_asset_cache.py` and `tools/inspect_rom_asset_cache.py`.

- The builder accepts a user-owned ROM, an output directory, and a source map.
- It extracts only cited ranges and emits the manifest plus hashes.
- It can include the known boot range `0x1000..0x1620`, but must refuse uncited “copy the whole ROM” behavior.
- It prints unresolved runtime requests needed to expand the cache.
- The inspector validates the manifest without launching the game and prints a compact table.

Add fixture tests using synthetic bytes to prove exact reads, suffix reads, hash rejection, overlap rejection, and missing-range rejection. Do not include a real ROM fixture.

### 4. Integrate provider reads into the game-specific hooks

Refactor the direct `recomp::get_rom()` calls in `app/main.cpp` so:

- `xg2_lhuf_decode` obtains its source through `AssetSource` and fails closed with a clear asset-range diagnostic.
- `xg2_stage_decompress_src` stages only the manifest-described suffix/range and reports the requested offset and purpose.
- boot data comes from the provider rather than `rom.begin()+0x1000`.
- diagnostic B1 inspection is explicitly marked diagnostics-only and cannot enable ROM fallback in `NoRom` mode.

Add command-line options to the existing `main(int, char**)` path: `--rom <path>` (development), `--asset-cache <dir>`, and `--no-rom`. Keep the existing default behavior for current users until cache validation is complete, but make `--no-rom` refuse to open `xg2.z64`.

### 5. Integrate the provider into librecomp PI I/O

Extend the runtime-facing API in `N64ModernRuntime/librecomp/include/librecomp/game.hpp` and `src/pi.cpp` with an optional cartridge read provider or callback. `do_rom_read` and `do_rom_pio` must use it for cache/no-ROM mode. Preserve the current vector-backed implementation for ROM mode.

Audit `N64ModernRuntime/librecomp/src/mods.cpp` call sites. In cache/no-ROM mode, reject ROM-dependent mod patching with a clear message unless the requested operation is proven not to execute. Do not silently return empty data.

### 6. Add runtime telemetry and fail-closed diagnostics

Record source mode, manifest hash, requested ranges, served byte counts, and the first missing/invalid request in `xg2_data/asset_source.log`. Add a one-line startup summary:

`asset-source mode=<rom|cache|no-rom> manifest=<hash> rom-fallback=<disabled|enabled>`

In `NoRom`, any attempted raw ROM access terminates with a nonzero exit and a diagnostic naming the call site/category. This is required to distinguish a real ROM-free run from one that merely happened not to touch a path.

### 7. Validate progressively

Run these gates in order:

1. Static inventory `--check` passes.
2. Cache manifest synthetic tests pass.
3. ROM mode still builds and boots exactly as before.
4. Cache mode serves the known boot range and reports the next missing range without opening `xg2.z64`.
5. Expand the source map from observed, cited requests until cache mode reaches the existing boot/menu/race milestone.
6. Run with `--no-rom` and move/rename `xg2.z64`; confirm the process reaches the same milestone and the log shows zero ROM fallback.
7. Repeat after clearing `xg2_data/xg2.z64` and any generated copies. Search the process output and source inventory for unexpected ROM reads.

Document every newly covered range and its evidence in `docs/superpowers/progress/2026-08-21-rom-free-runtime-progress.md`.

## Completion criteria

- The inventory covers every runtime `get_rom`/raw cartridge access in the current N64 recomp path.
- Cache validation and synthetic provider tests pass.
- ROM mode remains functional.
- No-ROM mode never opens or synthesizes `xg2.z64`, fails closed on missing data, and eventually reaches the agreed parity milestone using only the extracted cache.
- The final progress note clearly separates verified cache-backed behavior from unresolved asset requests.
