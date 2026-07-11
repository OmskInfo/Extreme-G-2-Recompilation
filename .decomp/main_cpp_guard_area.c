            return 1;
        }
    }
    return 0;
}

// func_800FC670(arg0,...) is a race-update physics step: it reads arg0->unk44/unk4C/unk50/unk174 and
// accumulates forces. When arg0 is NULL/uninitialized (an object not set up) it faults on arg0->unk50
// (READ at 0x80000050). Skip the step when arg0 is out of RDRAM -- guard-and-advance so the race update
// keeps running past the unbuilt object instead of crashing (the crash was ending the race at ~frame 1109).
extern "C" int xg2_fc670_guard(uint8_t* rdram, recomp_context* ctx) {
    uint32_t a0 = (uint32_t)ctx->r4;
    if (a0 < 0x80000000u || a0 >= 0x80800000u) {
        static int n = 0;
        if (n++ < 8) { printf("[fc670] skip: arg0=0x%08X not in RDRAM (uninit object)\n", a0); fflush(stdout); }
        return 1;
    }
    return 0;
}

// Guard for func_80137228 -- chase-camera / per-object transform build, called from the camera
// dispatcher (func_80097F10). It writes to arg0+0x228+0x71 (= +0x299) when building the per-object
// transform block. When arg0 is NULL/uninitialized (a racer/object not yet set up by race-init,
// which happens routinely in our recomp because race-init aborts early) the write faults and
// kills the render thread -- leaving the camera + HUD blank and the race "stuck" forever.
// xg2_camfix scrubbing the GLOBAL chase-camera fields isn't enough because func_80137228 reads/
// writes the per-object chase block at +0x200..+0x300, which camfix leaves alone. Skip the build
// when arg0 is out of RDRAM so the camera dispatcher advances past the unbuilt object (mirrors
// xg2_fc670_guard and xg2_576fc_guard which fixed the same symptom for adjacent callers).
extern "C" int xg2_137228_guard(uint8_t* rdram, recomp_context* ctx) {
    uint32_t a0 = (uint32_t)ctx->r4;
    if (a0 < 0x80000000u || a0 >= 0x80800000u) {
        static int n = 0;
        if (n++ < 8) { printf("[137228] skip bad object ptr: a0=0x%08X (per-obj transform build -> advance past unbuilt obj)\n", a0); fflush(stdout); }
        return 1;
    }
    return 0;
}

// Force racer0's transform block (0x00..0x48) to the known-good start-line values when the position is
// invalid (NaN/near-zero). Called at RENDER time (PREPEND on func_8006D1EC, after the physics has run
// and NaN'd the racer) so the 3D scene render + camera-build read a finite transform instead of NaN.
// Test: if the DL histogram then shows matrices+triangles (was mtx=0 tris=22), the NaN racer was
// gating the whole 3D scene render.
extern "C" void xg2_force_racer(uint8_t* rdram, recomp_context* ctx) {
    (void)ctx;
    static const float good[19] = {
        6887.8f, 1184.6f, 6452.9f, -0.0f,
        6932.2f, 1191.5f, 6494.4f,
        6843.4f, 1177.7f, 6411.3f,
        6932.2f, 1191.5f, 6494.4f,
        6843.4f, 1177.7f, 6411.3f,
        0.0f, 1.0f, 0.0f };
    // Force UNCONDITIONALLY every render frame: the physics re-NaNs the racer each frame, and the 3D
    // scene render bails on a NaN racer (empty DL). Forcing the transform every render keeps the racer
    // valid so the track renders continuously (bike parked at the start line). USER CONFIRMED: with the
