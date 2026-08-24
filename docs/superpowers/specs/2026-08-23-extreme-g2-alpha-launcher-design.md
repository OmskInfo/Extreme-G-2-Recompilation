# Extreme-G 2 Alpha ROM Launcher Design

**Date:** 2026-08-23

## Goal

Create a small native Windows launcher for the N64 Extreme-G 2 recompilation. The
launcher must make the first public alpha easy to start while preserving the
project's clean-room boundary: users provide their own ROM and assets, and the
release contains only the launcher, native recomp executable, compatibility
files, and documentation.

This is a launcher around a static recompilation. It is not an emulator, does
not execute MIPS instructions at runtime, and cannot turn an arbitrary ROM into
a supported game. The native recompilation remains the source of game logic;
the ROM or extracted cache supplies the user-owned game data required by the
current runtime.

## Current Runtime Contract

The existing `xg2` host already supports these explicit source modes:

- `xg2.exe --rom PATH` reads a user-selected ROM-backed source.
- `xg2.exe --asset-cache DIR` reads a validated extracted cache.
- `xg2.exe --no-rom` is a development-only cache-only check.

The launcher will use those existing options rather than adding a second asset
loader or changing recompiled game behavior. The first alpha defaults to ROM
mode because it is the least surprising path for a new user. Cache mode becomes
available when the selected cache has a valid manifest for the same ROM.

## Supported ROM Identity

The launcher validates the image before starting the game:

1. Read the image without modifying the user's file.
2. Detect the supported N64 byte order from the header.
3. Normalize byte order in memory or into a launcher-owned cache file.
4. Check the exact supported file size and SHA-256.
5. Report the expected revision and the observed hash when validation fails.

The current development identity is the 12 MiB USA image:

```text
size: 12582912 bytes
sha256: 7076BCD14BF4278DE8CEBE836C37AB48A3B74B21EC03AF32D54BC55BA9900D53
```

These values are compatibility metadata, not a substitute for distributing
the ROM. Future supported revisions must be added as explicit manifest entries
with their own tested runtime data; silently accepting a near match is not
allowed.

## Launcher Layout

The first alpha bundle is portable and has this shape:

```text
Extreme-G 2 Launcher.exe
xg2.exe
runtime/                 native runtime DLLs and required support files
README.txt
LICENSES/
```

The launcher resolves the bundle root from its own executable path. It starts
`xg2.exe` with that directory as the working directory, so a shortcut or a
different current directory cannot break relative paths. User settings and
launcher-owned normalized data are stored below `%LOCALAPPDATA%\\Extreme-G-2`.

The release ZIP must not contain a ROM, extracted copyrighted assets, private
PC reverse-engineering output, debug captures, or development-only research
files.

## User Flow

1. The launcher opens with the last selected ROM, if it still exists.
2. The user chooses `Select ROM...` or accepts the remembered path.
3. The launcher validates the image and shows the supported revision.
4. The user chooses `ROM mode` or a compatible `Extracted cache`.
5. The launcher shows the selected executable, source mode, and working path.
6. `Launch` starts the native recomp and records the child process exit code.

The first alpha does not add graphics, gameplay, multiplayer, texture, or
rendering settings. Those belong to the existing runtime or later launcher
work. Keeping the first UI narrow makes failures attributable to source
selection and process setup.

## Error Handling

Errors must be actionable and must stop before launching the game:

- missing ROM: ask the user to select a file;
- unsupported extension or unreadable file: show the file error;
- wrong byte order: normalize only when the header identifies a supported
  order;
- wrong size or hash: show expected and observed values;
- missing `xg2.exe` or runtime files: report the incomplete bundle;
- invalid cache manifest: identify the cache path and validation failure;
- child-process launch failure: report the Windows error and working directory.

No failure path should silently fall back to another ROM, an arbitrary cache, or
the user's Steam/PC installation.

## Implementation Boundaries

The launcher should be a separate target under `launcher/` and should depend
only on Win32, the C++ standard library, and the small validation code it owns.
It must not include recompiled game globals or duplicate `AssetSource` logic.
The application remains responsible for runtime source selection and asset
reads; the launcher only validates, selects, and passes the source path.

The initial implementation should add:

- a ROM validator with byte-order tests;
- a settings file for the last ROM and cache path;
- a native file picker and compact status window;
- process launch with an explicit argument list and bundle working directory;
- a portable packaging script that checks the release contents;
- a README section describing legal ROM requirements and supported revision.

## Verification

Before publishing the alpha:

1. Unit-test big-endian, little-endian, and byte-swapped header detection.
2. Unit-test wrong size, wrong hash, missing file, and unreadable file errors.
3. Test launch from a shortcut whose current directory is unrelated.
4. Test ROM mode from the selected path and cache mode from a valid manifest.
5. Move the ROM away and confirm the launcher fails with a clear message.
6. Confirm the release ZIP contains no ROM or extracted game asset.
7. Run the alpha through boot, menus, track loading, and the known drivable
   race path on a clean Windows machine.

The proposed first release tag is `v0.1.0-alpha.1`. It should be published as
a GitHub prerelease only after the portable ZIP passes the checks above. The
source repository can be updated independently of the binary prerelease.

## Non-Goals

- supporting arbitrary N64 ROMs;
- distributing the ROM or extracted assets;
- emulating the N64 CPU or hardware;
- changing the recompiled game logic;
- replacing RT64/Vulkan;
- adding multiplayer or a full mod manager to the first launcher build;
- claiming ROM-free runtime until the existing ROM-access audit is complete.
