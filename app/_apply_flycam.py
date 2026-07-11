#!/usr/bin/env python3
"""Apply three exact-string edits to app/main.cpp for the XG2_FLYCAM host-controlled
free-fly debug camera. Idempotent: each edit is gated on a unique anchor; if the
RESULT line is already present, the edit is skipped (so re-runs are safe).
"""
import sys
PATH = r'app\main.cpp'
s = open(PATH, 'r', encoding='latin1').read()

edits = [
    # 1) xg2_camfix: skip on flycam (the band's anchor-on-bike write would otherwise
    #    overwrite the host-controlled eye/tgt/up each frame).
    (
        'static bool doforce = getenv("XG2_NOFORCE") == nullptr;\n    if (!doforce) return;\n    uint32_t camp = 0x80090EA0u;',
        'static bool doforce = getenv("XG2_NOFORCE") == nullptr;\n    if (!doforce) return;\n    if (getenv("XG2_FLYCAM") != nullptr) return;    // XG2_FLYCAM: host fly-cam writes this struct\n    uint32_t camp = 0x80090EA0u;',
    ),
    # 2) xg2_force_racer: gate the per-bike view-object camera write on !flycam.
    #    Insert a check after the letintro line; the camera-write block follows
    #    immediately after the camp back-pointer read.
    (
        'static bool letintro = getenv("XG2_LETINTRO") != nullptr;\n    uint32_t camp = *(uint32_t*)(rdram + ((bike + 0x568u) & 0x1FFFFFFF));',
        'static bool letintro = getenv("XG2_LETINTRO") != nullptr;\n    // XG2_FLYCAM: skip the per-bike view-object write so the host fly-cam can\n    // drive the view independent of xg2_force_racer\'s parked-pose default.\n    static bool g_flycam_active = getenv("XG2_FLYCAM") != nullptr;\n    if (g_flycam_active) goto flycam_skip;\n    uint32_t camp = *(uint32_t*)(rdram + ((bike + 0x568u) & 0x1FFFFFFF));',
    ),
    # 2b) Inject the skip-label BEFORE the n++ final log, so flycam-active exits
    #     cleanly but the [(force-racer] banner still fires once.
    (
        '    } else if (n < 4) {\n        printf("[force-cam] bike+0x568 = %08X (not a camera ptr)\\n", camp);\n    }\n\n    if (n++ < 4) { printf("[force-racer] render-time: forced racer0 transform + camera to start line\\n"); fflush(stdout); }\n}',
        '    } else if (n < 4) {\n        printf("[force-cam] bike+0x568 = %08X (not a camera ptr)\\n", camp);\n    }\nflycam_skip:;\n\n    if (n++ < 4) { printf("[force-racer] render-time: forced racer0 transform + camera to start line\\n"); fflush(stdout); }\n}',
    ),
]

ok = 0
skip = 0
for old, new in edits:
    if old in s:
        s = s.replace(old, new, 1)
        ok += 1
        print(f'[OK] edit {ok+skip}/{len(edits)} applied')
    else:
        # check if already applied
        new_lines = new.count('\n')
        if new[:120].rstrip() in s:
            skip += 1
            print(f'[skip] edit already present ({skip})')
        else:
            print(f'[FAIL] anchor not found for edit; first 80 chars:')
            print(repr(old[:80]))
            sys.exit(2)

# ---- append the xg2_flycam function definition just before "starting runtime (blocks)..." ----
FLYCAM_C = r'''
// ============================================================================
// XG2_FLYCAM (=1) -- Host-controlled free-fly debug camera (N64 recomp).
//
// Override the chase camera with WASD + RMB-look + E/Q up/down, Shift boost, R reset.
// Lives in the host (not a recompiled game function): reads keyboard/mouse, holds
// eye/tgt/up in host memory, and on every func_80097F10 entry (camera dispatcher)
// writes them into the game's GLOBAL chase camera struct at 0x80090EA0
// (eye@+0x0, tgt@+0xc, up@+0x18, eye-vel@+0x24).
//
// Why this exists: when the recomp's chase camera goes NaN the race renders black
// (geometry+textures are present in the framebuffer, but the view-matrix is
// degenerate). With the fly-cam ON, the chase is bypassed and the user can fly
// anywhere in the scene to confirm geometry/textures are present independent
// of the chase-cam NaN bug. Force-racer's per-bike and camfix's global camera
// writes both early-out when flycam is active so the user's pose sticks.
//
// Inputs:  WASD move (forward/back/left/right in eye-relative frame)
//          E/Q   climb / descend
//          RMB   hold + move mouse to look (yaw/pitch, pitch clamped +-86 deg)
//          Shift 5x speed boost
//          R     reset to default vantage (above the parked bike, looking at it)
//          K     reorient only -- yaw/pitch -> 0, no teleport
//
// World units are RAW N64 game units (the same space as the recomp'd tracker;
// bike parked pose ~6887,1184,6452). Movement step matches the dispatcher
// rate (~30 Hz): 23.3 units walking, 150 units sprinting -- ~700 / 4500 u/s.
// ============================================================================
struct FlycamHostState {
    bool init = false;
    float x = 0.0f, y = 0.0f, z = 0.0f;
    float yaw = 0.0f, pitch = 0.0f;
    POINT last_mouse{0, 0};
    bool last_rmb = false;
    uint32_t last_frame = 0;
};
static FlycamHostState g_flycam_host;

extern "C" void xg2_flycam(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    if (getenv("XG2_FLYCAM") == nullptr) return;

    // one-time init: seed the host pose from the live racer so we start
    // somewhere interesting (above the parked bike), not empty space.
    if (!g_flycam_host.init) {
        uint32_t bike = 0x80170880u;
        float bx = *(float*)(rdram + (bike & 0x1FFFFFFF));
        float by = *(float*)(rdram + ((bike + 4) & 0x1FFFFFFF));
        float bz = *(float*)(rdram + ((bike + 8) & 0x1FFFFFFF));
        if (bx == bx && by == by && bz == bz && (bx > 1000.0f || bx < -1000.0f)) {
            g_flycam_host.x = bx + 600.0f;
            g_flycam_host.y = by + 350.0f;
            g_flycam_host.z = bz + 600.0f;
        } else {
            g_flycam_host.x = 5500.0f; g_flycam_host.y = 2500.0f; g_flycam_host.z = 7000.0f;
        }
        GetCursorPos(&g_flycam_host.last_mouse);
        g_flycam_host.init = true;
        static int once = 0;
        if (once++ < 1) {
            printf("[flycam] ON -- WASD move / RMB mouselook / E-Q climb / Shift boost / R reset / K reorient\n");
            fflush(stdout);
        }
    }

    // resolve RMB + cursor each call
    bool rmb_now = (GetAsyncKeyState(VK_RBUTTON) & 0x8000) != 0;
    POINT mouse_now; GetCursorPos(&mouse_now);
    if (rmb_now && !g_flycam_host.last_rmb) g_flycam_host.last_mouse = mouse_now;
    g_flycam_host.last_rmb = rmb_now;

    // integrate input ONCE per game-frame (camera dispatcher fires per game tick).
    uint32_t frame = *(uint32_t*)(rdram + ((0x80173D08u) & 0x1FFFFFFF));
    if (frame != g_flycam_host.last_frame) {
        g_flycam_host.last_frame = frame;
        if (GetAsyncKeyState('R') & 0x8000) {
            uint32_t bike = 0x80170880u;
            float bx = *(float*)(rdram + (bike & 0x1FFFFFFF));
            float by = *(float*)(rdram + ((bike + 4) & 0x1FFFFFFF));
            float bz = *(float*)(rdram + ((bike + 8) & 0x1FFFFFFF));
            g_flycam_host.x = bx + 600.0f; g_flycam_host.y = by + 350.0f; g_flycam_host.z = bz + 600.0f;
            g_flycam_host.yaw = g_flycam_host.pitch = 0.0f;
        }
        if (GetAsyncKeyState('K') & 0x8000) { g_flycam_host.yaw = g_flycam_host.pitch = 0.0f; }
        if (rmb_now) {
            float dx = (float)(mouse_now.x - g_flycam_host.last_mouse.x);
            float dy = (float)(mouse_now.y - g_flycam_host.last_mouse.y);
            constexpr float kSens = 0.0045f;             // rad per pixel
            g_flycam_host.yaw   -= dx * kSens;
            g_flycam_host.pitch -= dy * kSens;
            if (g_flycam_host.pitch >  1.5f) g_flycam_host.pitch =  1.5f;
            if (g_flycam_host.pitch < -1.5f) g_flycam_host.pitch = -1.5f;
            g_flycam_host.last_mouse = mouse_now;
        }
        constexpr float step = 23.3f;
        constexpr float sstep = 150.0f;
        bool shift = (GetAsyncKeyState(VK_SHIFT) & 0x8000) != 0;
        float dxdy = shift ? sstep : step;
        float cy = cosf(g_flycam_host.yaw),   sy = sinf(g_flycam_host.yaw);
        float cp = cosf(g_flycam_host.pitch), sp = sinf(g_flycam_host.pitch);
        float fx = sy * cp, fy = sp, fz = cy * cp;       // forward
        float rx = cy,           rz = -sy;               // right (yaw-only, no upward tilt)
        if (GetAsyncKeyState('W') & 0x8000) { g_flycam_host.x += fx * dxdy; g_flycam_host.y += fy * dxdy; g_flycam_host.z += fz * dxdy; }
        if (GetAsyncKeyState('S') & 0x8000) { g_flycam_host.x -= fx * dxdy; g_flycam_host.y -= fy * dxdy; g_flycam_host.z -= fz * dxdy; }
        if (GetAsyncKeyState('D') & 0x8000) { g_flycam_host.x += rx * dxdy; g_flycam_host.z += rz * dxdy; }
        if (GetAsyncKeyState('A') & 0x8000) { g_flycam_host.x -= rx * dxdy; g_flycam_host.z -= rz * dxdy; }
        if (GetAsyncKeyState('E') & 0x8000) { g_flycam_host.y += dxdy; }
        if (GetAsyncKeyState('Q') & 0x8000) { g_flycam_host.y -= dxdy; }
    }
    if (!rmb_now) g_flycam_host.last_mouse = mouse_now;

    // write the GLOBAL chase-camera struct: eye, tgt, up, eye-vel.
    constexpr float FAR = 2000.0f;            // raw units look-ahead
    float cy2 = cosf(g_flycam_host.yaw), sy2 = sinf(g_flycam_host.yaw);
    float cp2 = cosf(g_flycam_host.pitch), sp2 = sinf(g_flycam_host.pitch);
    float txh = g_flycam_host.x + sy2 * cp2 * FAR;
    float tyh = g_flycam_host.y + sp2 * FAR;
    float tzh = g_flycam_host.z + cy2 * cp2 * FAR;
    const uint32_t CAMP = 0x80090EA0u;
    float* cam = (float*)(rdram + (CAMP & 0x1FFFFFFF));
    cam[0] = g_flycam_host.x;  cam[1] = g_flycam_host.y;  cam[2] = g_flycam_host.z;
    cam[3] = txh;              cam[4] = tyh;              cam[5] = tzh;
    cam[6] = 0.0f;             cam[7] = 1.0f;             cam[8] = 0.0f;
    for (int i = 9; i < 12; i++) cam[i] = 0.0f;            // zero eye-vel (kill spring)
}

'''
ANCHOR = '    printf("starting runtime (blocks)...\\n"); fflush(stdout);'
if ANCHOR in s and 'extern "C" void xg2_flycam' not in s:
    s = s.replace(ANCHOR, FLYCAM_C + ANCHOR, 1)
    print(f'[OK] flycam function appended')
elif 'extern "C" void xg2_flycam' in s:
    print(f'[skip] flycam function already present')
else:
    print('[FAIL] "starting runtime (blocks)..." anchor not found')
    sys.exit(2)

open(PATH, 'w', encoding='latin1').write(s)
print(f'wrote {PATH}: {len(s)} bytes ({ok} edits applied, {skip} skipped)')
