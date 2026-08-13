# RTX Remix Capture Compatibility Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Determine and, where possible, fix the missing-camera and pre-transformed-vertex compatibility boundary so RTX Remix can produce a real USD/DDS capture without changing the normal OpenXG2 profile.

**Architecture:** Add an isolated capture-test launcher under `%LOCALAPPDATA%\\OpenXG2\\RtxRemixCaptureTestRuntime`. Extend the existing 32-bit window shim with passive D3D9 transform, state, draw, and frame diagnostics. The first implementation does not rewrite draw calls; it proves the observed camera and vertex path, enables Remix's documented vertex-capture settings, validates capture output, and classifies any remaining blocker.

**Tech Stack:** Windows PowerShell, MinGW i686 C11 DLL build, Direct3D 9 COM vtables, RTX Remix 1.5.2 runtime, JSON/USDA/DDS filesystem validation.

## Global Constraints

- Keep the normal direct RTX profile and the OpenXG2 launcher behavior unchanged when capture-test switches are absent.
- Never modify or delete files under `C:\\Program Files (x86)\\Steam\\steamapps\\common\\Extreme-G 2`.
- Use only the unpacked/research-compatible runtime files already staged by the project; do not add the Steam DRM executable to source control.
- Do not enable `-EnableLegacyTextureHook`; that mixed Remix/D3D9 path previously crashed.
- Diagnostics must call the original COM method unchanged and must not inspect or rewrite vertex-buffer contents in this phase.
- Capture success means USD-family output plus captured texture/material output, not merely a visible Remix overlay.
- Use ASCII source and documentation.

## File Map

- Modify: `C:\\Users\\pi\\game\\openxg2\\run_pc_rtx_remix_direct.ps1` to add opt-in capture compatibility settings, draw tracing, isolated flags, and manifest fields.
- Create: `C:\\Users\\pi\\game\\openxg2\\run_pc_rtx_remix_capture_test.ps1` as the one-command capture profile entry point.
- Create: `C:\\Users\\pi\\game\\openxg2\\verify_pc_rtx_remix_capture.ps1` to verify process/module/settings/diagnostic state and print capture status.
- Create: `C:\\Users\\pi\\game\\openxg2\\restore_pc_rtx_remix_capture.ps1` to stop and optionally remove only the marked capture-test runtime.
- Create: `C:\\Users\\pi\\game\\openxg2\\tools\\validate_rtx_remix_capture.ps1` to scan capture output and write a deterministic JSON report.
- Modify: `C:\\Users\\pi\\game\\openxg2\\engine\\xg2_window_shim.c` for passive D3D9 state/draw/frame diagnostics.
- Modify: `C:\\Users\\pi\\game\\openxg2\\docs\\RTX_REMIX_DIRECT_PROFILE.md` with capture-test commands and interpretation.
- Create: `C:\\Users\\pi\\game\\openxg2\\tools\\test_rtx_remix_capture_profile.ps1` for parser, isolation, and report-format checks.

---

### Task 1: Add isolated capture-profile controls

**Files:**
- Modify: `C:\\Users\\pi\\game\\openxg2\\run_pc_rtx_remix_direct.ps1`
- Create: `C:\\Users\\pi\\game\\openxg2\\run_pc_rtx_remix_capture_test.ps1`
- Test: `C:\\Users\\pi\\game\\openxg2\\tools\\test_rtx_remix_capture_profile.ps1`

**Interfaces:**
- `run_pc_rtx_remix_direct.ps1` accepts new opt-in switches `-CaptureCompatibility` and `-TraceDraws` and preserves existing defaults.
- `run_pc_rtx_remix_capture_test.ps1` launches with `RuntimeDir = $env:LOCALAPPDATA\\OpenXG2\\RtxRemixCaptureTestRuntime`, `-TextureMode Original`, `-CaptureCompatibility`, `-TraceTransforms`, and `-TraceDraws`.
- The staged manifest adds Boolean fields `CaptureCompatibility` and `TraceDraws`.

- [ ] **Step 1: Add switches and isolated paths.**

Add these parameters beside the existing trace switches:

```powershell
[switch]$CaptureCompatibility,
[switch]$TraceDraws,
```

Add the draw flag beside `$traceFlag`:

```powershell
$drawTraceFlag = Join-Path $stageRoot 'openxg2-trace-d3d9-draws.flag'
```

When `-TraceDraws` is present, create that file; otherwise remove it. Add `TraceDraws = [bool]$TraceDraws` and `CaptureCompatibility = [bool]$CaptureCompatibility` to the manifest.

- [ ] **Step 2: Write explicit capture settings only for the opt-in profile.**

After the stage is populated and before `Start-Process`, add:

```powershell
$stageRtxConfig = Join-Path $stageRoot 'rtx.conf'
if ($CaptureCompatibility) {
    @(
        'rtx.captureInstances = True'
        'rtx.captureOverwriteExistingCapture = True'
        'rtx.captureShowMenuOnHotkey = True'
        'rtx.captureHotKey = CTRL, SHFT, Q'
        'rtx.useVertexCapture = True'
        'rtx.useVertexCapturedNormals = True'
        'rtx.useWorldMatricesForShaders = True'
    ) | Set-Content -LiteralPath $stageRtxConfig -Encoding Ascii
}
```

Do not write this block when `-CaptureCompatibility` is absent. The normal profile may retain its existing user configuration.

- [ ] **Step 3: Create the one-command capture launcher.**

Create `run_pc_rtx_remix_capture_test.ps1` with this exact entry behavior:

```powershell
$ErrorActionPreference = 'Stop'
$scriptRoot = Split-Path -Parent $MyInvocation.MyCommand.Path
$runtime = Join-Path $env:LOCALAPPDATA 'OpenXG2\RtxRemixCaptureTestRuntime'
& (Join-Path $scriptRoot 'run_pc_rtx_remix_direct.ps1') `
    -RuntimeDir $runtime `
    -StopExisting `
    -RebuildStage `
    -TextureMode Original `
    -ViewDistance Maximum `
    -Width 1920 `
    -Height 1080 `
    -Fps 60 `
    -CaptureCompatibility `
    -TraceTransforms `
    -TraceDraws
if ($LASTEXITCODE -ne 0) { throw "Capture profile launch failed with exit code $LASTEXITCODE." }
Write-Host "Capture runtime: $runtime"
Write-Host 'Use Alt+X -> Developer Settings -> Enhancements -> Capture Scene.'
Write-Host 'Capture a menu scene first, then run verify_pc_rtx_remix_capture.ps1.'
```

- [ ] **Step 4: Add profile static tests.**

The test script must parse all three PowerShell files with `System.Management.Automation.Language.Parser::ParseFile`, assert the capture runtime contains `RtxRemixCaptureTestRuntime`, assert the normal default contains `RtxRemixDirectRuntime`, assert `Program Files (x86)\\Steam` appears only as a source path, and assert the capture script passes `-CaptureCompatibility`, `-TraceTransforms`, and `-TraceDraws`.

- [ ] **Step 5: Run the tests.**

Run:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\\tools\\test_rtx_remix_capture_profile.ps1
```

Expected output includes `PowerShell parse tests passed` and `capture profile isolation tests passed`.

- [ ] **Step 6: Commit.**

```powershell
git add -f run_pc_rtx_remix_direct.ps1 run_pc_rtx_remix_capture_test.ps1 tools/test_rtx_remix_capture_profile.ps1
git commit -m "feat: add isolated RTX Remix capture profile"
```

### Task 2: Add passive D3D9 camera and draw diagnostics

**Files:**
- Modify: `C:\\Users\\pi\\game\\openxg2\\engine\\xg2_window_shim.c`
- Modify: `C:\\Users\\pi\\game\\openxg2\\build_xg2_window_shim.ps1` only if the compiler command needs a new source/header.
- Test: `C:\\Users\\pi\\game\\openxg2\\tools\\test_rtx_remix_capture_profile.ps1`

**Interfaces:**
- Existing `openxg2-trace-d3d9.flag` continues to enable transform tracing.
- New `openxg2-trace-d3d9-draws.flag` enables passive draw diagnostics.
- New log: `openxg2-d3d9-draws.log`.
- Existing `openxg2-d3d9-transforms.log` gains a `camera_candidate` marker when projection and view matrices have both been observed.

- [ ] **Step 1: Add diagnostic state.**

Add the following state near the existing D3D9 trace globals:

```c
static BOOL g_d3d9_draw_trace_enabled;
static volatile LONG g_d3d9_current_fvf;
static volatile LONG g_d3d9_draw_calls;
static volatile LONG g_d3d9_indexed_draw_calls;
static volatile LONG g_d3d9_up_draw_calls;
static volatile LONG g_d3d9_indexed_up_draw_calls;
static volatile LONG g_d3d9_transformed_draw_calls;
static volatile LONG g_d3d9_present_count;
static void *g_d3d9_vertex_declaration;
static void *g_d3d9_vertex_shader;
static DWORD g_d3d9_stream0_stride;
static DWORD g_d3d9_last_draw_tick;
static DWORD g_d3d9_frame_sequence;
```

Use `InterlockedIncrement` for counters and only record pointer values; never dereference a vertex declaration, shader, or vertex buffer in this phase.

- [ ] **Step 2: Add passive method wrappers at the documented D3D9 vtable indices.**

Patch these indices from `traced_d3d9_create_device` using the existing `patch_vtable_entry` helper:

```text
Present                  17
DrawPrimitive            81
DrawIndexedPrimitive     82
DrawPrimitiveUP          83
DrawIndexedPrimitiveUP   84
SetVertexDeclaration     87
SetFVF                   89
SetVertexShader          92
SetStreamSource          100
```

Each wrapper must update the diagnostic state, increment its counter, call the saved original pointer with identical arguments, and return the original HRESULT. The signatures must match `tools\\mingw32\\i686-w64-mingw32\\include\\d3d9.h` exactly.

Use the FVF position mask to classify transformed submissions without touching vertex memory:

```c
static BOOL is_transformed_fvf(DWORD fvf)
{
    return (fvf & D3DFVF_POSITION_MASK) == D3DFVF_XYZRHW;
}
```

- [ ] **Step 3: Add bounded draw-summary logging.**

At most once per 1000 milliseconds, write one line to `openxg2-d3d9-draws.log` containing fields like this concrete example:

```text
frame=42 presents=126 draws=318 indexed=204 up=114 indexed_up=0 transformed=114 fvf=0x00000144 decl=0x00000000 shader=0x00000000 stride=20 camera=1
```

Reset the interval counters after writing. `camera=1` requires both a finite projection matrix and a finite view matrix observed since device creation. Keep the existing transform log format intact.

- [ ] **Step 4: Read the new flag and initialize state.**

In `read_requested_resolution`, set `g_d3d9_draw_trace_enabled` from `openxg2-trace-d3d9-draws.flag`, reset all counters, and write `D3D9 draw tracing requested` through `write_log`. If the flag is absent, no new vtable entries may be patched.

- [ ] **Step 5: Build the 32-bit shim.**

Run:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\\build_xg2_window_shim.ps1 -Force
```

Expected output: `Built 32-bit OpenXG2 window shim`. Any compiler warning is a failure because the build uses `-Werror`.

- [ ] **Step 6: Run a normal-profile regression launch.**

Run:

```powershell
.\run_pc_rtx_remix_direct.ps1 -StopExisting -TextureMode Original -ViewDistance Maximum -Fps 60
```

Expected: the game opens, no draw trace file is created in the normal runtime, and the existing `openxg2-window.log` enhancement markers remain present. Stop it with `.\restore_pc_rtx_remix_direct.ps1`.

- [ ] **Step 7: Commit.**

```powershell
git add -f engine/xg2_window_shim.c engine/openxg2_window.dll build_xg2_window_shim.ps1 tools/test_rtx_remix_capture_profile.ps1
git commit -m "feat: trace D3D9 camera and draw compatibility state"
```

### Task 3: Add capture validation and rollback tooling

**Files:**
- Create: `C:\\Users\\pi\\game\\openxg2\\verify_pc_rtx_remix_capture.ps1`
- Create: `C:\\Users\\pi\\game\\openxg2\\restore_pc_rtx_remix_capture.ps1`
- Create: `C:\\Users\\pi\\game\\openxg2\\tools\\validate_rtx_remix_capture.ps1`
- Modify: `C:\\Users\\pi\\game\\openxg2\\tools\\test_rtx_remix_capture_profile.ps1`

**Interfaces:**
- `verify_pc_rtx_remix_capture.ps1 -RuntimeDir C:\\Users\\pi\\AppData\\Local\\OpenXG2\\RtxRemixCaptureTestRuntime -WaitSeconds 30` returns exit code 0 for a running, correctly staged profile and prints `CaptureStatus: none`, `CaptureStatus: partial`, or `CaptureStatus: complete`.
- `tools\\validate_rtx_remix_capture.ps1 -RuntimeDir C:\\Users\\pi\\AppData\\Local\\OpenXG2\\RtxRemixCaptureTestRuntime -OutputJson C:\\Users\\pi\\AppData\\Local\\OpenXG2\\RtxRemixCaptureTestRuntime\\capture_validation.json` writes the report and returns exit code 0 for complete output, 2 for partial output, and 3 for no output.
- `restore_pc_rtx_remix_capture.ps1 [-RemoveRuntime]` delegates only to the existing marked-runtime cleanup path.

- [ ] **Step 1: Implement capture scanning.**

Scan only these directories under the supplied runtime:

```powershell
$captureRoots = @(
    (Join-Path $RuntimeDir 'rtx-remix\\captures'),
    (Join-Path $RuntimeDir 'captures')
)
```

Count files by extension: `.usd`, `.usda`, `.usdc` as scene files; `.dds` as captured textures; `.json` and `.md` are metadata only. Do not count the project index or existing source PNGs as capture output.

- [ ] **Step 2: Write a deterministic report.**

Write this object as JSON:

```json
{
  "runtime": "C:\\\\Users\\\\pi\\\\AppData\\\\Local\\\\OpenXG2\\\\RtxRemixCaptureTestRuntime",
  "sceneFiles": 0,
  "textureFiles": 0,
  "sceneBytes": 0,
  "textureBytes": 0,
  "status": "none",
  "files": []
}
```

Set `status` to `complete` when at least one scene file and one DDS file exist, `partial` when only one category exists, and `none` when neither exists. Sort `files` by normalized full path for repeatability.

- [ ] **Step 3: Verify process and diagnostics.**

The verifier must confirm the manifest says `CaptureCompatibility=true` and `TraceDraws=true`, the game executable and Remix bridge run from the capture runtime, the expected local `d3d9.dll`, `DDraw.dll`, and `dxwrapper.dll` are loaded, and the capture-test flags/logs exist. It must print the last transform and draw log lines and the capture report status.

- [ ] **Step 4: Add safe rollback.**

The restore wrapper must invoke:

```powershell
& (Join-Path $PSScriptRoot 'restore_pc_rtx_remix_direct.ps1') `
    -RuntimeDir (Join-Path $env:LOCALAPPDATA 'OpenXG2\RtxRemixCaptureTestRuntime') `
    -RemoveRuntime:$RemoveRuntime
```

It must reject any runtime path that is not under `%LOCALAPPDATA%\\OpenXG2`.

- [ ] **Step 5: Test report behavior with synthetic files.**

Create a temporary runtime under `$env:TEMP`, run the validator with no files, one `.usda`, then one `.dds`, and assert exit codes 3, 2, and 0 respectively. Remove only that temporary directory after the test.

- [ ] **Step 6: Commit.**

```powershell
git add -f verify_pc_rtx_remix_capture.ps1 restore_pc_rtx_remix_capture.ps1 tools/validate_rtx_remix_capture.ps1 tools/test_rtx_remix_capture_profile.ps1
git commit -m "feat: validate and roll back RTX Remix captures"
```

### Task 4: Run the staged capture experiment

**Files:**
- Modify: `C:\\Users\\pi\\game\\openxg2\\docs\\RTX_REMIX_DIRECT_PROFILE.md`
- Create: `%LOCALAPPDATA%\\OpenXG2\\RtxRemixCaptureTestRuntime\\capture_validation.json` at runtime only.

**Interfaces:**
- The user runs one capture launcher and one verifier command; no manual DLL copying is needed.
- The result is classified from logs and capture files, not from the visual presence of the overlay.

- [ ] **Step 1: Launch the capture profile.**

Run from `C:\\Users\\pi\\game\\openxg2`:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\\run_pc_rtx_remix_capture_test.ps1
```

- [ ] **Step 2: Confirm baseline diagnostics.**

Run:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\\verify_pc_rtx_remix_capture.ps1
```

Before capturing, require at least one transform log line and one draw-summary line. If either is absent, stop and classify the bridge as not reaching the D3D9 device path.

- [ ] **Step 3: Capture a menu scene.**

In the live game, open `Alt+X`, choose **Developer Settings**, open **Enhancements**, ensure enhanced assets are disabled for capture, and click **Capture Scene**. Prefer a readable USDA capture if the runtime exposes the option. Wait for progress to finish.

- [ ] **Step 4: Validate the menu capture.**

Run:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\\tools\\validate_rtx_remix_capture.ps1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\\verify_pc_rtx_remix_capture.ps1
```

If `status=complete`, record the scene and texture file counts. If `status=none`, compare Remix logs with the diagnostic lines and classify the blocker as missing camera, transformed vertex path, or capture action not reaching the runtime.

- [ ] **Step 5: Capture a race scene only after menu evidence.**

Enter a race, wait until the chase camera and track are visible, then capture again. Require draw summaries with `camera=1` and a new scene file timestamp. Do not begin texture mapping until this passes.

- [ ] **Step 6: Run baseline rollback regression.**

Run:

```powershell
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\\restore_pc_rtx_remix_capture.ps1
powershell.exe -NoProfile -ExecutionPolicy Bypass -File .\\run_pc_rtx_remix_direct.ps1 -StopExisting -TextureMode Original -ViewDistance Maximum -Fps 60
```

Expected: the normal direct profile launches and still renders. Stop it with `restore_pc_rtx_remix_direct.ps1`.

- [ ] **Step 7: Update the documentation with evidence.**

Add the actual capture status, file counts, relevant Remix warnings, and diagnostic summary to `docs\\RTX_REMIX_DIRECT_PROFILE.md`. Do not call the route successful unless the validator reports `complete`.

- [ ] **Step 8: Commit the experiment notes.**

```powershell
git add -f docs/RTX_REMIX_DIRECT_PROFILE.md
git commit -m "docs: record RTX Remix capture compatibility result"
```

## Self-Review Checklist

- [ ] The normal profile has no behavior change without new opt-in switches.
- [ ] The capture profile cannot write to the Steam installation.
- [ ] Every new diagnostic wrapper calls its original method with unchanged arguments.
- [ ] Draw logging is bounded and does not write once per draw call.
- [ ] Capture status requires actual USD-family and DDS output.
- [ ] No task depends on the legacy texture hook.
- [ ] All PowerShell scripts have parser tests and all C changes compile with `-Werror`.
- [ ] The plan contains no placeholder task or unverified claim.
