# ROM-Free Runtime Asset Source Design

**Goal:** Let the N64 recomp use a verified, user-generated asset cache at runtime while retaining the ROM only as an explicit development and extraction source.

## Scope

This milestone covers the N64 recomp under `C:\Users\pi\game`. It does not change the PC reverse-engineering projects, the launcher, RT64, or gameplay behavior.

The current runtime still reads `xg2.z64` through `recomp::get_rom()` and `recomp::set_rom_contents()`. The migration must identify every such read before disabling the ROM.

## Design

Add a read-only `Xg2AssetSource` owned by the application layer. It will expose bounded byte reads by physical ROM offset, stream reads for compressed assets, source metadata, and an explicit missing-data error. A manifest records the supported ROM hash, extracted ranges/files, sizes, and hashes.

The first-run extractor receives a user-owned verified ROM, creates a cache keyed by the ROM hash, and writes only derived user data outside the repository. The extractor does not distribute or modify the ROM.

Runtime source selection has three modes:

- `rom`: existing development behavior;
- `cache`: extracted asset provider;
- `no-rom`: cache-only mode that fails closed on an uncovered ROM access.

The cache provider is introduced behind the existing decompression boundary first. It must not replace a read until the access has been classified as an asset read rather than boot code, section loading, or a diagnostic probe.

## Migration Gates

1. Static inventory of all runtime `get_rom`, `set_rom_contents`, raw ROM loads, and ROM-offset calculations.
2. Manifest and cache validation tests.
3. Cache-backed LHUF/B1 asset reads with byte-for-byte parity against the ROM source.
4. `--no-rom` startup test that reports the first uncovered access.
5. Boot-to-race test with the ROM moved away.

The ROM fallback remains available until gates 1-4 pass. No claim of ROM-free runtime is made before gate 5 passes.

## Non-Goals

- Rewriting the recompiled game logic.
- Replacing RT64 or changing rendering.
- Packaging proprietary ROM or extracted assets.
- Guessing asset ranges from filenames without source or runtime evidence.

## Success Criteria

The same supported ROM produces a validated cache. The cache-backed provider returns identical bytes for every covered read, the no-ROM mode fails only on an explicitly reported uncovered access during development, and the final no-ROM smoke test reaches the same boot/race checkpoint without opening `xg2.z64`.
