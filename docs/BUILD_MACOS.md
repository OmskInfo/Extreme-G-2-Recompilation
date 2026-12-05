# Building on macOS (Intel, Big Sur 11)

> **Experimental.** It builds and races on an Intel Mac under Big Sur (2026-12-05). This port carries over the fixes that made Tetrisphere
> (OmskInfo/Blocksphere), Beetle Adventure Racing (OmskInfo/beetle-adventure-racing-recomp),
> Robotron 64 (OmskInfo/Robotron64Recompiled) and Extreme-G (OmskInfo/ExtremeGRecomp) run on an Intel
> Mac under Big Sur with Xcode 13.2.1.
> Expect build errors on the first attempt. Report the **first** error a step prints, not only the
> last lines.

This build targets macOS 11 on Intel.

The game is Extreme-G 2 (USA), the ROM with SHA-1 `ed0a50086ef9a89f5b445c20ab6f365165959630`. You pick
it in the launcher the first time the game starts. The build itself does not need the ROM and needs no
Docker: the recompiled game code is already in the repository (`RecompOutput/`). Never commit or share
the ROM or the built game.

On macOS, RT64 renders with **Metal**. You do not need Vulkan or MoltenVK.

## What is different on macOS

All of these apply only to macOS; Windows and Linux builds are unchanged.

| Change | Where | Why | Turn it off |
|---|---|---|---|
| The submodules are built from a patched copy in `build-macos/lib` | `tools/build_macos.sh`, `tools/macos/patches/`, `EXTREMEG_LIB_DIR` in `CMakeLists.txt` | the fixes below touch submodule files; the checkouts stay clean | — |
| Standard headers are pre-included in every C++ file | `include/macos/macos_libcxx_prelude.h`, `CMakeLists.txt` | Xcode 13's libc++ (the newest on Big Sur) does not include them indirectly, and the pinned libraries rely on that | — |
| `<cuchar>` only where it exists; the game-start wait uses a mutex and condition variable instead of `std::atomic::wait` | `tools/macos/patches/N64ModernRuntime/0001` (librecomp `recomp.cpp`) | Xcode 13's libc++ has no `<cuchar>` and marks `std::atomic::wait`/`notify_all` unavailable | — |
| Five `string_view` constructions and three `toml::parse_file` calls changed | `tools/macos/patches/N64Recomp/0001` | Xcode 13's libc++ lacks the iterator-pair `string_view` constructor and `char8_t` support | — |
| `get_default_game_input_descriptions` is not `constexpr` | `tools/macos/patches/RecompFrontend/0001` (recompinput) | Xcode 13's libc++ has no constexpr `std::string` | — |
| FreeType is built from source (2.13.3, pinned) | `CMakeLists.txt` | macOS has no system FreeType; RmlUi needs it | — |
| 23 fixes to plume's Metal backend, compiled from a build-tree copy | `cmake/macos-rt64-patches.cmake`, `include/macos/plume_depth_debug.h` | macOS 11 lacks APIs plume uses (argument buffers Tier 2, `NSData` access); state bugs lost depth testing; Intel drivers skip clear-only passes; descriptor updates went into the wrong set | `PLUME_NO_EMPTY_CLEAR_WORKAROUND=1` for the clear fix |
| 3D draws always blend through the shader's second output | same file (`rt64_raster_shader.cpp` copy) | Intel Mac drivers otherwise store no depth for RT64's 3D draws, so hidden surfaces show through | `RT64_NO_DUAL_SOURCE_WORKAROUND=1` |
| RT64 "idle work" is off | `tools/macos/patches/RecompFrontend/0002` | the Intel driver crashed in that background dispatch | `EXTREMEG_RT64_IDLE_WORK=1` |
| Fullscreen is switched through SDL on the main thread, not RT64's `setFullScreen` | same patch, `src/main/main.cpp` | RT64's macOS path only toggles and loses track of the window's state; later launches came up distorted | — |
| The full community controller database (SDL_GameControllerDB) is loaded before `recompcontrollerdb.txt` | `tools/macos/gamecontrollerdb/`, `src/main/main.cpp`, `CMakeLists.txt` | `recompcontrollerdb.txt` only lists N64 and GameCube adapters, so a generic USB pad had no button layout and was ignored (Beetle and Robotron on the same Mac) | delete `gamecontrollerdb.txt` beside the executable |
| SDL's HIDAPI controller drivers are off | `src/main/main.cpp` | with a generic USB pad, macOS wrote past an SDL buffer and crashed at random | `SDL_JOYSTICK_HIDAPI=1` |
| The process ends with `_Exit` after the runtime has shut down | `src/main/main.cpp` | a static destructor crashed inside `free()` at exit in Beetle; all threads, saving included, are already joined | — |
| A crash prints a backtrace | `src/main/main.cpp` | something to report without a debugger | — |
| The linker wrapper is passed with `-B`, not `-fuse-ld=<path>` | `CMakeLists.txt` (`EXTREMEG_MACOS_LD64_WRAPPER`) | Xcode 13's clang rejects a path in `-fuse-ld` | `-DEXTREMEG_MACOS_LD64_WRAPPER=OFF` (mods that patch functions then fail) |
| The build makes a plain executable; `tools/macos/make_app.sh` wraps it into an `.app` | `CMakeLists.txt` (`EXTREMEG_MACOS_BUNDLE`, default `OFF`), `tools/macos/make_app.sh` | the template's CMake bundle step has not been tried on Big Sur; the script is the one the Robotron and Beetle ports use | `-DEXTREMEG_MACOS_BUNDLE=ON` for the template's bundle |

Every one of these was **found on Tetrisphere, Beetle Adventure Racing or Robotron 64**, which use the
same RT64 renderer and runtime. None has yet been measured on Extreme-G 2.

The Extreme-G 2 fixes to RT64 in `cmake/xg2-rt64-patches.cmake` apply on every platform, not only
macOS.

### Against this repository's pins

The submodule pins and every macOS patch are the ones the Extreme-G 1 macOS port uses, unchanged.
On an Intel Mac under Big Sur (2026-12-05) this tree builds, boots and races, with sound and 60 fps.

## 1. Install the tools (one time)

If you built Robotron 64 or Beetle Adventure Racing on this Mac, you already have all of these.

1. **Xcode 13.2.1** (the newest that runs on Big Sur). Install the full Xcode, open it once to accept
   the licence, then select it:

   ```bash
   sudo xcode-select -s /Applications/Xcode.app
   ```

   This must print a version, not an error: `xcrun -sdk macosx metal --version`

2. **CMake 3.20 or newer** (the macOS `.dmg` from cmake.org), with its tools on your PATH:

   ```bash
   echo 'export PATH="/Applications/CMake.app/Contents/bin:$PATH"' >> ~/.zshrc
   ```

3. **Ninja** (`ninja-mac.zip` from the Ninja releases page on GitHub), moved into a folder on your
   PATH:

   ```bash
   mkdir -p ~/bin && mv ~/Downloads/ninja ~/bin/ && chmod +x ~/bin/ninja
   echo 'export PATH="$HOME/bin:$PATH"' >> ~/.zshrc
   ```

4. **macholib** for Xcode's Python, used by the linker wrapper that keeps the code writable for mods:

   ```bash
   /usr/bin/python3 -m pip install --user macholib
   ```

Open a new Terminal window and check: `cmake --version; ninja --version`

## 2. Get the source and SDL2

```bash
git clone --recurse-submodules -b claude/project-thread-qff0mi https://github.com/OmskInfo/Extreme-G-2-Recompilation.git
cd Extreme-G-2-Recompilation
```

If you already have a clone, in it run
`git fetch origin && git checkout claude/project-thread-qff0mi && git submodule sync --recursive && git submodule update --init --recursive`.

Copy `SDL2.framework` into the project. If you built Extreme-G or Robotron 64, copy it from there:

```bash
mkdir -p .local/macos && cp -R ../ExtremeGRecomp/.local/macos/SDL2.framework .local/macos/
```

Otherwise download `SDL2-2.30.11.dmg` from the SDL releases page on GitHub, open it, and run
`mkdir -p .local/macos && cp -R /Volumes/SDL2/SDL2.framework .local/macos/`. `.local/` is git-ignored.

## 3. Build and run

```bash
tools/build_macos.sh
```

The first build fetches FreeType, compiles RT64 and its Metal shaders, and takes a while.
`tools/build_macos.sh --reconfigure` runs CMake's configure step again; `--clean` starts over.
`BUILD_TYPE=Release tools/build_macos.sh` changes the build type (default `RelWithDebInfo`, which keeps
symbols for backtraces). Compiler errors in submodule files point into `build-macos/lib/...`, the
patched copy; edit `lib/` or the patches, never the copy.

```bash
build-macos/build/ExtremeG2Recompiled
```

The launcher asks for your ROM the first time: pick your Extreme-G 2 `.z64`. A byte-swapped `.v64`
or `.n64` dump has to be converted to `.z64` first, for example with the byte swapper at
hack64.net/tools/swapper.php. Settings and saves go to `~/Library/Application Support/ExtremeG2Recompiled`.

**Controllers.** At startup the log lists every pad SDL sees, for example
`#0 "Generic USB Joystick" game_controller=1 guid=...`. `game_controller=0` means SDL has no button
layout for that pad; report the GUID.

**Expected from Beetle, not yet seen here:** with MS Anti-Aliasing at 2x or 4x, changing the window
size during a session filled Beetle's picture with garbage until a restart. MSAA None resized
cleanly.

## 4. Make an app

```bash
tools/macos/make_app.sh --install
```

This creates `.local/Extreme-G 2 Recompiled.app` from `build-macos/build` and copies it to
`/Applications`. Run it again after each rebuild.
If the build has no `lib/SDL2.framework`, the app uses the SDL2 the game was linked against, so it
runs on this Mac only.

* Settings and saves stay in `~/Library/Application Support/ExtremeG2Recompiled`, so replacing the
  app keeps them. The Controller Pak for controller 1 is `saves/controllerpak_1.mpk` there.
* The game's output goes to `~/Library/Logs/ExtremeG2Recompiled/game.log`. That file is what to report
  if the app misbehaves.
* The app is signed ad hoc for this Mac only. The first time, macOS may refuse to open it; then
  Control-click it in Applications, choose **Open**, and confirm.

The app contains game code recompiled from your ROM. Keep it for yourself; do not share or publish it.

## Reporting problems

A crash prints `*** ExtremeG2Recompiled crashed: signal ...` and a backtrace. For more detail, run it in
the debugger:

```bash
lldb -o run -- build-macos/build/ExtremeG2Recompiled
```

When it stops, type `bt`, press Return, and report the output. Type `quit` to exit.

Remove your user name and private paths from anything you share, and never attach the ROM, generated
code or saves.
