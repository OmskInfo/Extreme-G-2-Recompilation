# RTX Remix Capture Compatibility Design

**Status:** Design approved for implementation planning

## Goal

Make a separate diagnostic profile determine why RTX Remix loads the Extreme-G 2 compatibility path but produces no USD/DDS capture. The experiment must preserve the working launcher, HD texture path, timing hooks, and normal direct Remix profile.

## Observed Problem

The staged RTX Remix runtime loads and renders the game, but its log reports:

- no valid camera detected;
- draw calls using pre-transformed vertices, which the active Remix path does not currently support;
- no files under `rtx-remix/captures/materials` or `rtx-remix/captures/textures` after pressing Capture Scene.

The current OpenXG2 bridge forwards the original DirectDraw/D3D interfaces and adds targeted window, timing, projection, texture, and camera hooks. It does not yet prove that the camera matrices and legacy vertex submissions are exposed to Remix in a captureable form.

## Scope

### Included

- A capture-test profile isolated from the normal direct Remix profile.
- Explicit Remix compatibility settings for shader-based vertex capture and world-matrix use.
- Read-only bridge diagnostics for transform state, FVF/vertex format, draw calls, and frame boundaries.
- A menu-scene capture test followed by a race-scene capture test.
- Capture-output validation for USD/USDA/USDC and DDS files.
- A short diagnostic report identifying whether the blocker is configuration, camera state, vertex format, or the legacy bridge.
- A clean rollback switch that removes the test profile and leaves the normal profile unchanged.

### Excluded

- Replacing the DDraw bridge with a new renderer.
- Enabling the experimental legacy texture hook.
- Editing Steam-installed files.
- Mapping the existing 597 OpenXG2 PNG textures into Remix before a capture exists.
- Path-tracing or HD-material authoring.

## Architecture

The existing direct profile remains the baseline. A new capture-test profile stages its own `rtx.conf` and diagnostic runtime directory under `%LOCALAPPDATA%\\OpenXG2\\RtxRemixCaptureTestRuntime`. The test profile uses the same retail executable and isolated DLL staging, but its configuration enables Remix vertex-capture compatibility and writes diagnostics to the staged runtime.

The bridge diagnostics are passive: they record observed calls and values, then call the original function unchanged. Transform logs are rate-limited and include matrix identity changes, frame sequence, and whether a valid projection/view pair has been observed. Draw diagnostics record primitive type, vertex count, FVF or vertex-shader path, and whether the submission is identified as transformed/fixed-function UI geometry. No draw call is rewritten in the first pass.

## Data Flow

1. The capture-test launcher validates the supported Steam executable and stages isolated runtime files.
2. Remix loads `rtx.conf` with capture enabled, `rtx.useVertexCapture = True`, and world-matrix compatibility enabled.
3. The bridge observes transforms, vertex declarations/FVF, draw calls, and frame boundaries.
4. The user captures a menu scene using Remix's Developer Settings > Enhancements > Capture Scene.
5. The validator searches the staged capture directory and known runtime locations for USD-family and DDS output.
6. If a menu capture succeeds, the user repeats the test in a race scene.
7. The report classifies the result:
   - capture succeeded;
   - capture blocked by transformed vertices;
   - capture blocked by missing camera;
   - capture action not reaching the runtime;
   - runtime or bridge initialization failure.

## Success Criteria

- The normal direct profile still launches unchanged after the experiment.
- The capture-test profile starts without modifying the Steam directory.
- The Remix log confirms the test settings were loaded.
- The bridge diagnostic log contains at least one valid projection and view transform pair and frame-boundary records.
- A menu capture produces at least one USD/USDA/USDC file and associated DDS output, or the report identifies a concrete compatibility blocker with evidence.
- A failed capture is never described as successful merely because the Remix overlay appears.

## Safety and Rollback

- Use a separate staged runtime directory and separate log names.
- Do not enable `-EnableLegacyTextureHook`; that path previously crashed inside Remix's D3D9 runtime.
- Do not alter files under `C:\\Program Files (x86)\\Steam\\steamapps\\common\\Extreme-G 2`.
- Restore the normal direct profile by stopping the test process and relaunching `run_pc_rtx_remix_direct.ps1` without capture-test switches.

## Test Matrix

| Test | Expected evidence |
|---|---|
| Profile validation | Supported executable hash and isolated DLL paths |
| Remix settings | `useVertexCapture` and matrix settings in Remix log |
| Menu diagnostics | Projection/view/frame records without process crash |
| Menu capture | USD-family file plus DDS output |
| Race diagnostics | Camera and world transforms continue during gameplay |
| Race capture | Scene capture output or a classified blocker |
| Baseline regression | Normal direct profile still launches and renders |
