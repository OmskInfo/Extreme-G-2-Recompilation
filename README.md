# Extreme-G 2 Recompilation

This project is a clean-room, native Windows recompilation of the Nintendo 64 version
of Extreme-G 2 (1998). The original MIPS game code is statically recompiled to
native C/C++, while RT64 provides the N64 graphics runtime and Vulkan renderer.
This is not an emulator: game logic runs as native host code, with the original
game data supplied by the user at runtime.

## Cross-Platform Build (Linux and Intel macOS)

The root `CMakeLists.txt` builds the game on the recomp template (RecompFrontend launcher, RT64,
N64ModernRuntime) used by the other recomps, on Linux and on Intel Macs running macOS 11 Big Sur. It
compiles the recompiled code in `RecompOutput/`, unpacks the game's code from your ROM at boot, and
applies this game's RT64 fixes at build time (`cmake/xg2-rt64-patches.cmake`). See
[docs/BUILD_MACOS.md](docs/BUILD_MACOS.md) for the Mac. On Linux:

```bash
git submodule update --init --recursive
cmake -S . -B build-cmake -G Ninja -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ -DCMAKE_BUILD_TYPE=Release
cmake --build build-cmake --target ExtremeG2Recompiled
```

Run it from the repository root and pick your ROM in the launcher. The supported ROM is the USA
release with SHA-1 `ed0a50086ef9a89f5b445c20ab6f365165959630`. Audio is silent in this build for now.

The Windows build described below (`app/`) is the original fork's and is not maintained on this
layout: its submodules have moved to `lib/`.

## Current Status

The current work-in-progress build can:

- Boot through the legal screen, logos, menus, bike selection, and track loading.
- Start a live, drivable race at the original 30 FPS game rate.
- Render textured tracks, bikes, HUD elements, countdowns, and race effects.
- Draw weapons, shots, explosions and pickups, and edit the player name and controls on the Customize screen.
- Run the original physics and collision code through the recompilation.
- Map keyboard input to the N64 controller, including START.
- Run the RT64 renderer through Vulkan in a native Windows window.

Still in progress:

- Chase-camera behavior at crossed and vertical track sections.
- Full validation of every track, AI racer, weapon, and race mode.
- Widescreen inside races (menus and intro are widescreen; races stay 4:3).
- Graphics polish, draw distance, lighting, transparency, and effects.
- Removing temporary diagnostics and converting experiments into final fixes.

The detailed engineering journal is in [RECOMP_FINDINGS.md](RECOMP_FINDINGS.md).

## Legal and Clean-Room Notes

This repository does not include Acclaim game assets or a ROM. Supply a dump you
own locally. Do not commit ROMs, copyrighted game files, generated binaries, or
private extracted PC-version data.

The separate PC-version reverse-engineering project is intentionally excluded.
This repository is for the N64 recompilation only.

## Alpha Launcher Scope

The planned portable alpha launcher will let a user select a locally owned ROM,
validate it, choose ROM-backed or extracted-cache mode, and start the native
recompilation with the correct working directory and options. It is a launcher
for the static recompilation, not an emulator and not a replacement for the
original N64 hardware.

The launcher and runtime support the specific Extreme-G 2 ROM revision used by
this project. They do not accept arbitrary N64 ROMs. The current known-good
development image is the 12 MiB USA image with SHA-256
`7076BCD14BF4278DE8CEBE836C37AB48A3B74B21EC03AF32D54BC55BA9900D53`.
The launcher will reject a different image with a clear compatibility error.

The ROM, extracted cache, and copyrighted game assets will remain user-supplied
and will not be included in the source repository or release archives. The
first alpha package is intended to be a portable ZIP; an installer can follow
after the launch and cache workflows are stable.

## Repository Layout

```text
app/                 Extreme-G 2 host application and recomp integration code
RecompOutput/        Generated recompiled game code and declarations
.decomp/             Focused decompilation and camera/collision research
N64ModernRuntime/    N64Recomp host runtime submodule
N64Recomp/           N64Recomp toolchain submodule
RT64/                RT64 renderer submodule
tools/               Patch, decompilation, codec, collision, and oracle tools
tools/pj64/          Project64 comparison scripts
disasm_full/         Full disassembly reference data
asm/                 Small hand-audited assembly references
runtest/             C stubs and standalone recomp experiments
docs/screenshots/    README milestone screenshots
RECOMP_FINDINGS.md   Full investigation log and technical notes
```

The separate PC-version project and its output tree are not part of this
repository.

## Requirements

- Windows 10 or newer.
- MinGW-w64 with C/C++ support.
- Ninja and CMake.
- Python 3.10 or newer.
- A Vulkan-capable GPU.
- A legally obtained Extreme-G 2 N64 ROM dump.

The development checkout uses Windows, MinGW, Ninja, Vulkan, and a project
virtual environment at `.venv-splat/`.

## First Checkout

Clone the repository and initialize the renderer/runtime dependencies:

```powershell
git clone https://github.com/Darkluiside305/Extreme-G-2-Recompilation.git
cd Extreme-G-2-Recompilation
git submodule update --init --recursive
```

Place your own ROM in the repository root. The runtime accepts the local layout
used by this project, normally one of:

```text
xg2.z64
Extreme-G XG2 (USA).n64
```

ROM files are ignored by Git and must remain local.

## Build

The build order matters because the game executable links the RT64 static
library directly.

```powershell
# From the repository root.

# Regenerate the patched recompiled source.
python tools/patch_libultra.py

# Rebuild RT64 first whenever RT64 source changed.
ninja -C RT64/build

# Build the recomp application.
ninja -C app/build
```

If the project has not been configured yet, configure `RT64/build` and
`app/build` with the local CMake/MinGW toolchain before running Ninja. Existing
development checkouts already contain those configurations.

## Portable Release Launcher

Build the small native launcher separately from the game runtime:

```powershell
cmake -S launcher -B launcher/build -G Ninja `
  -DCMAKE_CXX_COMPILER=C:/mingw64_parent/mingw64/bin/g++.exe
cmake --build launcher/build --target extreme_g2_launcher extreme_g2_launcher_tests
launcher/build/extreme_g2_launcher_tests.exe
```

Create the portable alpha package from the current runtime build:

```powershell
.\tools\package_extreme_g2_release.ps1
```

The package is written to
`release/Extreme-G-2-Recompilation-v0.1.0-alpha.1.zip`. It contains the
launcher, native recomp executable, required runtime DLLs, and generated code
needed by the current build. It does not contain a ROM. Users extract the ZIP,
run `Extreme-G 2 Launcher.exe`, select their supported USA ROM, and launch the
game from there.

The executable is:

```text
app/build/xg2.exe
```

Required runtime DLLs must be beside the executable. The local development copy
also keeps a launch copy in the repository root for relative data paths.

## Run

Run from the repository root so relative game data paths resolve correctly:

```powershell
Start-Process .\app\build\xg2.exe -WorkingDirectory (Get-Location)
```

Alternatively, copy the executable and required DLLs beside the local ROM and
run `launch.bat`. The first Vulkan launch can occasionally fail while the GPU
runtime initializes. Close stale `xg2.exe` processes and retry with
`Start-Process`.

## Keyboard Controls

The game window must have focus before entering input. The recomp does not inject
controller presses when another window is focused.

```text
Enter or Space   START
X                A
Z or C            B
Shift            Z trigger
Q / E            L / R
Arrow keys       N64 D-pad
W A S D          Analog stick
I J K L          C-buttons
```

Automatic navigation and automatic button presses are disabled by default so
manual menu navigation and racing work normally.

## Camera Diagnostics

The camera uses the game's hidden collision/ribbon data, not the visible RT64
track meshes directly. At crossed sections, the camera can select a different
route segment from the bike and dip below the road. The diagnostic build can
record the selected hidden collision triangle:

```powershell
$env:XG2_CAMCOLLDBG = '1'
Start-Process .\app\build\xg2.exe -WorkingDirectory (Get-Location)
```

Drive through the troublesome section, then inspect:

```text
C:\Users\pi\game\camcollision.log
```

The log records the camera query point, selected collision triangle, camera and
bike route IDs, collision mesh pointer, and camera/bike positions. This is the
preferred way to distinguish malformed hidden collision data from a wrong route
selection.

Useful optional flags:

| Flag | Purpose |
| --- | --- |
| `XG2_CAMCOLLDBG=1` | Bounded camera collision evidence log. |
| `XG2_COLLDBG=1` | Collision-walk and surface-query tracing. |
| `XG2_EXECTRACE=1` | Bounded function execution trace. |
| `XG2_SHOT=1` | Periodic BMP screenshots. |
| `XG2_FLYCAM=1` | Experimental host free-fly camera. |
| `XG2_CAMMAP=1` | Camera/bike route map; may freeze at heavy crossings. |
| `XG2_OFFROAD=1` | Continuous collision logging; may freeze at heavy crossings. |
| `XG2_AUTONAV=1` | Testing-only automatic menu navigation. |
| `XG2_AUTOPRESS=1` | Testing-only automatic button injection. |
| `XG2_FORCE=1` | Obsolete parked-pose debugging forces; do not use for normal play. |

Heavy diagnostics are opt-in. They add logging or GDI work to game threads and
can expose timing-sensitive scheduler problems that do not occur during a plain
launch.

## Development Workflow

1. Reproduce the issue in a plain launch first.
2. Read the relevant decompilation and `RECOMP_FINDINGS.md` entry.
3. Add a bounded, opt-in diagnostic before changing behavior.
4. Compare recomp traces against Project64/oracle output when possible.
5. Make one scoped change and rebuild the affected dependency first.
6. Run a clean control test with all debug flags removed.

`tools/patch_libultra.py` is the central patch step. It regenerates
`RecompOutput/boot_code.c`; do not hand-edit that generated file. Edits to RT64
require `ninja -C RT64/build` before `ninja -C app/build`, otherwise the game may
link an old renderer library.

## Important Technical Findings

- The N64 game runs at 30 graphics frames per second by design.
- Race physics depends on time-multiplexed overlay 3 being decoded again at race
  load; skipping that decode corrupts collision constants.
- The chase camera performs its own collision walk on route/ribbon data.
- The bike and camera can therefore resolve different route segments at track
  crossovers even when the visible track mesh is correct.
- Collapsing the three collision triangle arguments creates a zero-area triangle,
  which produces a zero normal, NaNs, and a black scene.
- RT64 uses a larger host allocation than the N64's 8 MB address space; display
  list guards must use the host allocation bound and a command budget.

See [RECOMP_FINDINGS.md](RECOMP_FINDINGS.md) for addresses, traces, failed
experiments, and the full camera/HUD investigation.

## Roadmap

1. Identify and fix the remaining camera route/collision mismatch.
2. Validate all tracks, vertical roads, AI racers, weapons, and race modes.
3. Make diagnostics freeze-safe and remove obsolete experiments.
4. Finish graphics/effects parity and draw-distance work.
5. Extend widescreen into races.
6. Improve modding and online/multiplayer foundations after the 1:1 baseline.

## License

The original game, ROM, and assets remain the property of their respective
owners. This repository contains original compatibility/recompilation work and
research notes. Review the licenses of N64Recomp, N64ModernRuntime, RT64, and
other dependency submodules before redistributing a build.
