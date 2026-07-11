#!/usr/bin/env python3
"""Apply reviewer-flagged fixes to the recently-added xg2_flycam function.

Q5: mouse-look deltas are gated behind a per-frame counter. When the game
    halts (race-init stuck, paused), the cursor moves but yaw/pitch don't
    update. Move the RMB-delta block OUT of the frame-gate; keep WASD step
    inside (so movement stays quantized to game rate).

Q3: The chase-cam struct's mode field at +0x1DC may stay stale when we early-
    out xg2_camfix. Force cam mode = 0 (chase) so the camera body uses our
    eye/tgt/up with its own pure-look math instead of mode-specific paths.

Idempotent: each fix gates on a unique anchor.
"""
import sys
PATH = r'app\main.cpp'
s = open(PATH, 'r', encoding='latin1').read()

edits = [
    # ---- Q5: lift the RMB-delta block out of the per-frame gate ---------------
    # OLD: mouse + WASD/EQ inside frame != last_frame
    ('        if (GetAsyncKeyState(\'K\') & 0x8000) { g_flycam_host.yaw = g_flycam_host.pitch = 0.0f; }\n'
     '        if (rmb_now) {\n'
     '            float dx = (float)(mouse_now.x - g_flycam_host.last_mouse.x);\n'
     '            float dy = (float)(mouse_now.y - g_flycam_host.last_mouse.y);\n'
     '            constexpr float kSens = 0.0045f;             // rad per pixel\n'
     '            g_flycam_host.yaw   -= dx * kSens;\n'
     '            g_flycam_host.pitch -= dy * kSens;\n'
     '            if (g_flycam_host.pitch >  1.5f) g_flycam_host.pitch =  1.5f;\n'
     '            if (g_flycam_host.pitch < -1.5f) g_flycam_host.pitch = -1.5f;\n'
     '            g_flycam_host.last_mouse = mouse_now;\n'
     '        }\n'
     '        constexpr float step = 23.3f;\n'
     '        constexpr float sstep = 150.0f;\n'
     '        bool shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;\n'
     '        float dxdy = shift ? sstep : step;\n'
     '        float cy = cosf(g_flycam_host.yaw),   sy = sinf(g_flycam_host.yaw);'
     ,
     '        if (GetAsyncKeyState(\'K\') & 0x8000) { g_flycam_host.yaw = g_flycam_host.pitch = 0.0f; }\n'
     '        constexpr float step = 23.3f;\n'
     '        constexpr float sstep = 150.0f;\n'
     '        bool shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;\n'
     '        float stepNow = shift ? sstep : step;\n'
     '        float cy = cosf(g_flycam_host.yaw),   sy = sinf(g_flycam_host.yaw);'
     ),
    # mouse block (now OUTSIDE frame-gate, BEFORE scan of movement keys)
    ('    uint32_t frame = *(uint32_t*)(rdram + ((0x80173D08u) & 0x1FFFFFFF));\n'
     '    if (frame != g_flycam_host.last_frame) {'
     ,
     '    uint32_t frame = *(uint32_t*)(rdram + ((0x80173D08u) & 0x1FFFFFFF));\n'
     '    // mouse-look applies on every call while RMB is held -- per-frame-gating this\n'
     '    // would freeze yaw/pitch the moment the game halts (race-init crash, pause).\n'
     '    if (rmb_now) {\n'
     '        float dx = (float)(mouse_now.x - g_flycam_host.last_mouse.x);\n'
     '        float dy = (float)(mouse_now.y - g_flycam_host.last_mouse.y);\n'
     '        constexpr float kSens = 0.0045f;             // rad per pixel\n'
     '        g_flycam_host.yaw   -= dx * kSens;\n'
     '        g_flycam_host.pitch -= dy * kSens;\n'
     '        if (g_flycam_host.pitch >  1.5f) g_flycam_host.pitch =  1.5f;\n'
     '        if (g_flycam_host.pitch < -1.5f) g_flycam_host.pitch = -1.5f;\n'
     '        g_flycam_host.last_mouse = mouse_now;\n'
     '    }\n'
     '    if (frame != g_flycam_host.last_frame) {'
     ),
    # rename dxdy -> stepNow the move block (don't double-declare step)
    ('        if (GetAsyncKeyState(\'W\') & 0x8000) { g_flycam_host.x += fx * dxdy; g_flycam_host.y += fy * dxdy; g_flycam_host.z += fz * dxdy; }\n'
     '        if (GetAsyncKeyState(\'S\') & 0x8000) { g_flycam_host.x -= fx * dxdy; g_flycam_host.y -= fy * dxdy; g_flycam_host.z -= fz * dxdy; }\n'
     '        if (GetAsyncKeyState(\'D\') & 0x8000) { g_flycam_host.x += rx * dxdy; g_flycam_host.z += rz * dxdy; }\n'
     '        if (GetAsyncKeyState(\'A\') & 0x8000) { g_flycam_host.x -= rx * dxdy; g_flycam_host.z -= rz * dxdy; }\n'
     '        if (GetAsyncKeyState(\'E\') & 0x8000) { g_flycam_host.y += dxdy; }\n'
     '        if (GetAsyncKeyState(\'Q\') & 0x8000) { g_flycam_host.y -= dxdy; }'
     ,
     '        if (GetAsyncKeyState(\'W\') & 0x8000) { g_flycam_host.x += fx * stepNow; g_flycam_host.y += fy * stepNow; g_flycam_host.z += fz * stepNow; }\n'
     '        if (GetAsyncKeyState(\'S\') & 0x8000) { g_flycam_host.x -= fx * stepNow; g_flycam_host.y -= fy * stepNow; g_flycam_host.z -= fz * stepNow; }\n'
     '        if (GetAsyncKeyState(\'D\') & 0x8000) { g_flycam_host.x += rx * stepNow; g_flycam_host.z += rz * stepNow; }\n'
     '        if (GetAsyncKeyState(\'A\') & 0x8000) { g_flycam_host.x -= rx * stepNow; g_flycam_host.z -= rz * stepNow; }\n'
     '        if (GetAsyncKeyState(\'E\') & 0x8000) { g_flycam_host.y += stepNow; }\n'
     '        if (GetAsyncKeyState(\'Q\') & 0x8000) { g_flycam_host.y -= stepNow; }'
     ),
    # ---- Q3: also force cam mode = 0 (chase) so the body uses our eye/tgt/up ---
    ('    cam[6] = 0.0f;             cam[7] = 1.0f;             cam[8] = 0.0f;\n'
     '    for (int i = 9; i < 12; i++) cam[i] = 0.0f;            // zero eye-vel (kill spring)\n'
     '}'
     ,
     '    cam[6] = 0.0f;             cam[7] = 1.0f;             cam[8] = 0.0f;\n'
     '    for (int i = 9; i < 12; i++) cam[i] = 0.0f;            // zero eye-vel (kill spring)\n'
     '    // Q3 fix: force mode=0 (chase) so the body uses the look-at math with our eye/tgt/up\n'
     '    // instead of a stale mode (intros/replay/finish paths) that would ignore our pose.\n'
     '    cam[0x1DC / 4] = 0.0f;\n'
     '}'
     ),
]

ok = 0; skip = 0
for old, new in edits:
    if old in s:
        s = s.replace(old, new, 1)
        ok += 1
        print(f'[OK] fix {ok}/{len(edits)} applied')
    elif new[:120] in s:
        skip += 1
        print(f'[skip] fix {skip} already present')
    else:
        print(f'[FAIL] anchor not found; first 80 chars:')
        print(repr(old[:80]))
        sys.exit(2)

# also dump the `\u00b1` literal chars in flycam comments if any survived
open(PATH, 'w', encoding='latin1').write(s)
print(f'wrote {PATH} ({ok} applied, {skip} skipped)')
