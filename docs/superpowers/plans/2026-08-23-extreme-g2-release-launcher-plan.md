# Extreme-G 2 Release Launcher Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Build a portable native Windows launcher that validates the supported user-owned N64 ROM and starts the existing native recompilation with the correct bundle working directory.

**Architecture:** Keep the launcher in a separate `launcher/` CMake target. Put pure ROM identity and byte-order validation in `rom_validator.*`, and keep Win32 window/process code in `launcher.cpp`. Package the launcher beside `xg2.exe`, the required runtime DLLs, and the existing generated `extracted/` runtime data; never copy a ROM into the package.

**Tech Stack:** C++20, MinGW-w64, CMake, Ninja, Win32 API, Common Dialogs, Windows BCrypt SHA-256, PowerShell packaging.

## Global Constraints

- Support only the 12 MiB USA ROM identity recorded in the design spec.
- Never distribute a ROM, extracted user assets, PC reverse-engineering output, or debug captures.
- Launch `xg2.exe` with the bundle directory as its working directory.
- Do not modify existing game logic, RT64 code, or unrelated dirty working-tree files.
- Keep the first launcher limited to ROM selection, validation, remembered path, and launch.

---

### Task 1: Add the pure ROM validation library

**Files:**
- Create: `launcher/rom_validator.h`
- Create: `launcher/rom_validator.cpp`
- Create: `launcher/rom_validator_tests.cpp`
- Create: `launcher/CMakeLists.txt`

**Interfaces:**
- `xg2_launcher::RomValidationResult validate_file(const std::filesystem::path&)` reads a file and validates size, byte order, and SHA-256.
- `xg2_launcher::ByteOrder detect_byte_order(std::span<const uint8_t, 4>)` recognizes z64, n64, and v64 headers.
- `xg2_launcher::std::string sha256_hex(std::span<const uint8_t>)` returns lowercase hexadecimal SHA-256.

- [ ] **Step 1: Write the failing tests**

```cpp
assert(detect_byte_order({0x80, 0x37, 0x12, 0x40}) == ByteOrder::BigEndian);
assert(detect_byte_order({0x40, 0x12, 0x37, 0x80}) == ByteOrder::LittleEndian);
assert(detect_byte_order({0x37, 0x80, 0x40, 0x12}) == ByteOrder::ByteSwapped);
assert(detect_byte_order({0, 1, 2, 3}) == ByteOrder::Unknown);
```

- [ ] **Step 2: Run the test to verify it fails**

Run `cmake -S launcher -B launcher/build -G Ninja -DCMAKE_CXX_COMPILER=C:/mingw64_parent/mingw64/bin/g++.exe` followed by `cmake --build launcher/build --target extreme_g2_launcher_tests`.

Expected result: configuration fails because the validator files and test target do not exist.

- [ ] **Step 3: Implement validation**

Use the exact constants below in `rom_validator.cpp`:

```cpp
constexpr uint64_t kSupportedSize = 12582912;
constexpr char kSupportedSha256[] =
    "7076BCD14BF4278DE8CEBE836C37AB48A3B74B21EC03AF32D54BC55BA9900D53";
```

Read the complete file into memory, reject a size other than `kSupportedSize`, detect the first four bytes, compute SHA-256 over the original file bytes with BCrypt, and compare case-insensitively to `kSupportedSha256`. Return a message containing the expected and observed size/hash on failure. Do not rewrite the user's file.

- [ ] **Step 4: Run the test to verify it passes**

Run `cmake --build launcher/build --target extreme_g2_launcher_tests` and `launcher/build/extreme_g2_launcher_tests.exe`.

Expected result: all header, missing-file, wrong-size, and hash-format tests pass.

- [ ] **Step 5: Commit**

```powershell
git add launcher/rom_validator.h launcher/rom_validator.cpp launcher/rom_validator_tests.cpp launcher/CMakeLists.txt
git commit -m "feat: validate supported Extreme-G 2 ROM"
```

### Task 2: Build the native launcher window

**Files:**
- Create: `launcher/launcher.cpp`
- Modify: `launcher/CMakeLists.txt`

**Interfaces:**
- The GUI calls `validate_file()` before enabling Launch.
- The GUI launches `<bundle>\xg2.exe --rom <selected path>` through `CreateProcessW` with `<bundle>` as `lpCurrentDirectory`.
- Settings are stored in `%LOCALAPPDATA%\Extreme-G-2\launcher.ini` as one UTF-16 path line.

- [ ] **Step 1: Add the Win32 controls**

Create a `WinMain` window with a title, selected-ROM read-only edit control, `Select ROM...`, `Launch`, and `Exit` buttons, plus a status label. Use `GetOpenFileNameW` with filters for `.n64`, `.z64`, `.v64`, and all files. Keep Launch disabled until validation succeeds.

- [ ] **Step 2: Add validation status and persistence**

On startup, read the settings path, validate it if it exists, and show `Ready: supported USA ROM` or the exact validation error. After a successful selection, save the path under `%LOCALAPPDATA%\Extreme-G-2` and enable Launch.

- [ ] **Step 3: Add process launch**

Resolve the launcher directory with `GetModuleFileNameW`. Require `xg2.exe` and `extracted\full_code.bin` beside it before starting. Build a mutable quoted command line containing `xg2.exe --rom "<path>"`, call `CreateProcessW` with the bundle directory as the current directory, close process/thread handles, and show a launch failure message if Windows rejects the process.

- [ ] **Step 4: Build and smoke-test the GUI**

Run `cmake --build launcher/build --target extreme_g2_launcher`. Start the executable from PowerShell with a different current directory and confirm the window opens, ROM selection reports the known-good hash, and Launch remains disabled for a copied invalid file.

- [ ] **Step 5: Commit**

```powershell
git add launcher/launcher.cpp launcher/CMakeLists.txt
git commit -m "feat: add portable Extreme-G 2 launcher window"
```

### Task 3: Add portable release packaging

**Files:**
- Create: `tools/package_extreme_g2_release.ps1`
- Create: `release/README.txt`
- Modify: `README.md`

**Interfaces:**
- Packaging consumes `launcher/build/extreme_g2_launcher.exe`, `app/build/xg2.exe`, `extracted/`, and runtime DLLs beside `app/build/xg2.exe`.
- Packaging produces `release/Extreme-G-2-Recompilation-v0.1.0-alpha.1.zip`.

- [ ] **Step 1: Implement the package script**

The script must create a fresh stage directory under `release/Extreme-G-2-Recompilation-v0.1.0-alpha.1`, copy the launcher as `Extreme-G 2 Launcher.exe`, copy `xg2.exe`, copy `extracted/`, copy `SDL2.dll`, `dxcompiler.dll`, `dxil.dll`, `libgcc_s_seh-1.dll`, `libstdc++-6.dll`, and `libwinpthread-1.dll` from the app build directory, reject any staged `*.n64`, `*.z64`, or `*.v64`, write `release/README.txt`, and create the ZIP with `Compress-Archive`.

- [ ] **Step 2: Document user steps**

The release README must say: extract the ZIP, click `Extreme-G 2 Launcher.exe`, select a legally owned supported ROM, click Launch, and keep the ROM outside the release folder. It must state that the package is a native recompilation, not an emulator, and that only the tested USA revision is supported.

- [ ] **Step 3: Update the source README**

Add the launcher build command, package command, bundle layout, and the exact alpha limitation without promising audio, Controller Pak, multiplayer, or arbitrary ROM support.

- [ ] **Step 4: Commit**

```powershell
git add tools/package_extreme_g2_release.ps1 release/README.txt README.md
git commit -m "build: package portable alpha launcher"
```

### Task 4: Verify and publish the alpha artifact

**Files:**
- Modify: `docs/superpowers/progress/2026-08-23-release-launcher-progress.md`

- [ ] **Step 1: Run deterministic checks**

Run the validator tests, launch the GUI from `C:\Windows`, run the package script, list the ZIP contents, and assert that no ROM extension is present:

```powershell
launcher\build\extreme_g2_launcher_tests.exe
Push-Location C:\Windows
Start-Process 'C:\Users\pi\game\launcher\build\extreme_g2_launcher.exe'
Pop-Location
.\tools\package_extreme_g2_release.ps1
tar -tf release\Extreme-G-2-Recompilation-v0.1.0-alpha.1.zip
```

- [ ] **Step 2: Test the real launch path**

Extract the ZIP to a temporary directory, select the known-good local ROM, and confirm the launcher starts `xg2.exe` with the bundle as its working directory. Record whether boot reaches the existing supported menu/race state; do not modify runtime behavior in the launcher to hide a game failure.

- [ ] **Step 3: Write the progress note**

Record the package path, build commit, tested ROM hash, test results, and known limitations in `docs/superpowers/progress/2026-08-23-release-launcher-progress.md`.

- [ ] **Step 4: Commit and push source**

```powershell
git add docs/superpowers/progress/2026-08-23-release-launcher-progress.md
git commit -m "docs: record alpha launcher verification"
git push origin main
```

- [ ] **Step 5: Publish the prerelease**

Create GitHub prerelease tag `v0.1.0-alpha.1` and attach the ZIP only after the ZIP-content check and clean extraction launch test pass. Do not attach a ROM or private extracted PC data.

## Self-Review

- The plan covers the approved design's ROM validation, portable layout, process working directory, explicit errors, no-ROM packaging rule, and alpha release workflow.
- No runtime gameplay or renderer code is changed.
- All new functions and paths are named explicitly; no placeholder constants or guessed ROM identities remain.
- Existing dirty files are never staged by the commands above.
