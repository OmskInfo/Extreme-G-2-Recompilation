# Extreme-G 2 Portable Launcher Progress

**Date:** 2026-08-23
**Milestone:** `v0.1.0-alpha.1`

## Completed

- Added a native Win32 launcher under `launcher/`.
- Added exact N64 header detection for z64, n64, and v64 byte orders.
- Added Windows BCrypt SHA-256 validation for the tested 12 MiB USA ROM.
- Added remembered ROM selection under `%LOCALAPPDATA%\\Extreme-G-2`.
- Added process launch with the release bundle as the working directory.
- Added a portable PowerShell package script.
- Kept ROMs, copyrighted assets, and PC reverse-engineering output out of the package.

## Verification

- `extreme_g2_launcher_tests.exe`: passed.
- Launcher started from `C:\Windows`: passed; window title was `Extreme-G 2 Launcher`.
- Staged `xg2.exe --help`: passed with exit code 0.
- Package required entries: all present.
- Package ROM entries: 0.
- Package entry count: 247.
- Package SHA-256: `1541257BD1EFE94726C65AF98B6E55A17DFAB00C6639E95E6EE06FDE0FAAAFD7`.

## Package

```text
release/Extreme-G-2-Recompilation-v0.1.0-alpha.1.zip
```

The package contains the launcher, native recomp executable, required runtime
DLLs, and the generated code image required by the current build. A user must
select a legally owned supported USA ROM after extracting the ZIP.

## Known Limitations

- Only the tested USA ROM revision is accepted.
- The launcher currently exposes ROM mode; extracted-cache selection remains a
  later launcher option.
- The alpha is limited to the current supported boot/menu/race path.
- Audio, Controller Pak saving, full graphics parity, multiplayer, and arbitrary
  ROM revisions remain outside this release.
