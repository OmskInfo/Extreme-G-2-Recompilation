# Direct RTX Remix Profile

This profile launches the retail `xg2pc.exe` directly through RTX Remix. It
does not start `Play Extreme G-2.exe` and does not use `OpenXG2 Launcher.exe`.
The normal Steam installation is left untouched.

## What is preserved

The staged runtime starts from the current Steam directory, so it retains the
retail assets and the existing OpenXG2 enhancement boundary:

- `DDraw.dll` and `dxwrapper.dll`
- `dxwrapper.ini`
- `openxg2_window.dll`
- the original executable and `BULK`, `TRACKS`, `BIKES`, and other game data
- the rebuilt `engine\openxg2_window.dll` is overlaid only in the staged copy
- HD texture replacements are staged and recorded, but are not applied by the
  default Remix compatibility mode. Remix owns the D3D9 boundary, so a Remix
  capture/material mapping must be created before these textures can appear.
  Original textures remain the fallback in this profile.
- draw-distance and fog controls
- the presentation-rate environment used by the window shim

In the normal direct profile, the following OpenXG2 enhancements remain active
and are verified from `openxg2-window.log` after startup:

- horizontal-plus widescreen projection
- extended or maximum race draw distance
- reduced race fog scale
- aspect-safe HUD and texture rectangles
- retail 30 Hz simulation with an optional 60 Hz presentation split
- race synchronization and effect pacing
- window handling and the existing wrapper configuration

`OpenXG2ModTest.dll` is disabled in the staged copy by default. Use
`-EnableModLab` only when deliberately testing that experimental module.

## Launch

From `C:\Users\pi\game\openxg2`:

```powershell
.\run_pc_rtx_remix_direct.ps1 -StopExisting -RebuildStage `
  -TextureMode HD -ViewDistance Maximum `
  -Width 1920 -Height 1080 -Fps 60
```

The same command can be run from:

```text
C:\Users\pi\game\openxg2\run_pc_rtx_remix_direct.bat
```

The profile supplies `SteamAppId=582260` and `SteamGameId=582260` to the
direct child process, then restores those environment variables in the
PowerShell host. The launch arguments remain the retail-compatible
`-d1 -i1 -w... -h... -s90` profile.

Useful switches:

```text
-TextureMode Original       Use original textures; no HD files are staged
-ViewDistance Original      1x draw distance and retail fog scale
-ViewDistance Extended      2x draw distance
-ViewDistance Maximum       3x draw distance
-Fps 30 | 60 | 120           Presentation target; simulation remains retail
-AntiAliasing 0|2|4|8       Override staged dxwrapper.ini for this profile
-EnableModLab                Keep OpenXG2ModTest.dll active in the stage
-EnableLegacyTextureHook     Experimental: re-enable the old HD D3D9 hook with Remix
-DisableWindowShim            Diagnostic: remove only the staged shim hook
-ShowTextureStatus           Show the existing texture counter/status overlay
-RtxStyle                    Enable the existing RTX-style enhancement flag
-RtxUi                       Enable the existing live RTX controls flag
-TraceTransforms             Enable the existing D3D9 transform trace flag
-CaptureCompatibility        Use the isolated Remix capture settings
-TraceDraws                  Record bounded D3D9 camera/draw summaries
-NoLaunch                    Stage and validate files without starting the game
```

The stage is reused on later launches. Add `-RebuildStage` after changing the
Steam-side wrapper, executable, or enhancement DLLs. The no-shim mode is for
diagnosis only; it keeps the HD/draw-distance/FPS environment but temporarily
removes the staged `LoadCustomDllPath` entry so we can tell whether the crash is
inside the window shim or in the legacy DirectDraw-to-D3D9 boundary. The normal
direct profile now uses the shim's `OPENXG2_RTX_REMIX=1` compatibility mode:
projection, draw distance, fog, window handling, and the retail timing split stay
available, while OpenXG2's D3D9 texture and transform interception is skipped.

That last part is intentional in the default profile. The current OpenXG2 HD replacement hook and
transform tracer sit on the same D3D9 boundary that RTX Remix owns. Enabling
both paths caused the legacy address-lookup crash seen in the earlier test. The
profile therefore keeps the HD PNGs staged and records them in the manifest,
but does not claim they are active in Remix mode. They need a separate
Remix-native texture mapping pass before they can be used without reintroducing
that conflict. `-EnableLegacyTextureHook` is an isolated experiment that tests
the old replacement hook with Remix; it may crash or leave textures unchanged.
Use the normal OpenXG2 launcher profile when the existing HD replacement hook
itself is required.

The current test result is explicit: the legacy hook loaded the PNG replacements
but crashed inside Remix's `d3d9.dll` when the mixed device path was exercised.
That mode is therefore not a supported way to enable HD textures.

## Verification

While the staged game is running:

```powershell
.\verify_pc_rtx_remix_direct.ps1
```

Verification identifies the staged process by its full path and checks that it
loaded local `d3d9.dll`, `DDraw.dll`, and `dxwrapper.dll`, that the staged
`NvRemixBridge.exe` is running, and that the shim log contains the expected
enhancement markers. Logs are kept in:

```text
%LOCALAPPDATA%\OpenXG2\RtxRemixDirectRuntime\
```

## Making a real Remix texture mod

The OpenXG2 PNG names are hashes from the OpenXG2 D3D9 hook. RTX Remix uses
its own captured material and texture mapping, so copying those PNGs into
`OpenXG2TexturePack\replacements` is not enough. Use the Remix developer menu
to capture a frame or scene, then ingest the captured textures and assign the
HD images to the captured materials in the Remix Toolkit. The packaged Remix
mod belongs under the staged runtime's `rtx-remix\mods` directory. Until that
mapping exists, the direct profile intentionally displays the retail textures.

The preparation helper creates a reviewable workspace from the current OpenXG2 HD
pack:

```powershell
.\tools\prepare_rtx_remix_hd.ps1 -Rebuild
```

The workspace is created at
`%LOCALAPPDATA%\OpenXG2\RtxRemixDirectRuntime\rtx-remix\projects\OpenXG2-HD`.

To capture a real scene, launch the stable profile, press `Alt-X`, open Developer
Settings, open Enhancements, disable enhanced assets for the capture, choose a name,
and capture as `USDA` when that option is available. Then refresh the project index:

```powershell
.\tools\prepare_rtx_remix_hd.ps1 -ScanCapture
```

Open the capture in the RTX Remix Toolkit, ingest the images from
`assets\source_png`, and assign them to the captured material properties. Save the
Toolkit project/package into a separate folder such as
`C:\Users\pi\Documents\OpenXG2\OpenXG2-HD-Remix-Mod`.

That folder must contain actual Remix USD/material layers and ingested texture files;
the 16-character OpenXG2 PNG names alone are not a valid Remix mod. Launch the mapped
package through the isolated profile with:

```powershell
.\run_pc_rtx_remix_direct.ps1 -StopExisting -TextureMode HD `
  -RemixModDir 'C:\Users\pi\Documents\OpenXG2\OpenXG2-HD-Remix-Mod'
```

The launcher stages that folder under `rtx-remix\mods\OpenXG2-HD`, records the file
count in `openxg2_rtx_remix_direct_manifest.json`, and the verifier rejects a missing
or empty selected mod. Without `-RemixModDir`, an already staged mapped mod is kept;
the profile does not silently delete it.

## Capture compatibility test

The capture experiment has its own runtime and does not modify the Steam
installation or the normal direct profile. Launch it with:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\run_pc_rtx_remix_capture_test.ps1
```

This stages the original retail textures under
`%LOCALAPPDATA%\OpenXG2\RtxRemixCaptureTestRuntime`, enables Remix's documented
vertex-capture settings, and creates bounded D3D9 transform and draw logs.
With the game running, open `Alt+X`, choose `Developer Settings`, open
`Enhancements`, and click `Capture Scene`. Then validate the result:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\verify_pc_rtx_remix_capture.ps1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\tools\validate_rtx_remix_capture.ps1
```

The validator reports `none`, `partial`, or `complete`. `complete` requires at
least one `.usd`, `.usda`, or `.usdc` scene and at least one captured `.dds`
texture. Overlay visibility alone is not capture success. Stop and remove only
the isolated test runtime with:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\restore_pc_rtx_remix_capture.ps1 -RemoveRuntime
```

### Observed 2026-08-12 baseline

The capture profile launched the staged executable and local Remix chain. The
shim installed `SetTransform`, `Present`, all four draw-method, FVF, vertex
declaration, vertex shader, and stream-source observers. The draw log recorded
about 50-60 presents per second and about 22,000-41,000 `DrawPrimitiveUP` calls
per interval. The observed submissions were pre-transformed FVF geometry:
`transformed` matched `up` and the FVF was `0x000001c4`.

The transform log observed only an identity projection and no view transform,
so the diagnostic `camera` field remained `0`. Remix also logged `not detecting
a valid camera` and `Skipped drawcall, using pre-transformed vertices which
isn't currently supported`. This proves the D3D9 boundary is reached and
diagnosed, but does not prove that a user-triggered scene capture can produce
USD/DDS output. Do not call the route successful until the validator reports
`complete`.

## Rollback

Stop the isolated profile and retain the staged files:

```powershell
.\restore_pc_rtx_remix_direct.ps1
```

Remove only the marked isolated profile:

```powershell
.\restore_pc_rtx_remix_direct.ps1 -RemoveRuntime
```

This rollback never restores or deletes files in the Steam directory. The
normal OpenXG2 launcher and the existing Steam-side profile remain separate.

## Important limitation

RTX Remix is a DirectX 9 replacement layer. Extreme-G 2 reaches that boundary
through the existing legacy DirectDraw/Direct3D compatibility path, so this is
an experimental interposer stack rather than a native RTX renderer for the
original DirectDraw API. If the game reaches a blank frame or crashes, use the
verification log and remove the staged profile; do not overwrite the working
Steam installation.
