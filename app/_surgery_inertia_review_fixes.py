#!/usr/bin/env python3
"""
Reviewer-driven follow-up patch on top of _surgery_inertia_zero.py.

BLOCKING #1 (no phase gate): the override (and its now-velocity-zero write)
was firing in phase >= 0, so it would corrupt attract-mode cinematic camera
animations when the camera is deliberately far from the bike. Gate the OVERRIDE
on the racing phase (R(0x80181E48) == 0u) so the entire feature (3 failure
modes + velocity zero + printf) is inert on phase 2/3/4.

BLOCKING #2 (layout unverified): the velocity offsets 0x80090EA0+0x24/+0x28/+0x2C
were inferred from cam_good[12] in xg2_force_racer; if any offset is wrong we
silently corrupt an unrelated field. Print the field values once before
zeroing, so the running game confirms (or denys) the layout assumption.

NICE-TO-HAVE (bisective Y-only toggle): XG2_CAMANCHOR2_YONLY=1 makes the
velocity-zero only zero the Y axis, so we can isolate whether the observed
dip is purely vertical vs also has lateral residual.

2 byte-level surgeries, CRLF-aware:

  EDIT-E: replace the velocity-zero inner-loop body with [vel-verify] one-shot
          probe + axis mask + 60-write batch counter. Single string replace.
  EDIT-F: add `&& R(0x80181E48) == 0u` to the override predicate.
"""

import sys

PATH = "app" + "\\" + "main.cpp"
CRLF = b"\r\n"

def read():
    with open(PATH, "rb") as f:
        return f.read()

def write(d):
    with open(PATH, "wb") as f:
        f.write(d)

def must_replace(d, old, new, label, *, unique=True):
    n = d.count(old)
    if n == 0:
        print(f"FAIL [{label}] oldString not found; aborting before any edit.")
        sys.exit(2)
    if unique and n != 1:
        print(f"FAIL [{label}] oldString matches {n} places; expected exactly 1. Aborting.")
        sys.exit(3)
    d2 = d.replace(old, new, 1)
    print(f"CHANGED [{label}] ok ({len(new)-len(old):+d} bytes, {n} match)")
    return d2

def main():
    d = read()
    sz0 = len(d)
    print(f"FILE SIZE: {sz0}", end="")

    # ----------- EDIT-E: [vel-verify] probe + axis mask + 60-tick counter ----
    #
    # Single replace of the inner-loop body of EDIT-B. Inner loop currently is:
    #   for (int vi = 0; vi < 3; vi++) *(uint32_t*)(rdram + (VEL_OFF[vi] & 0x1FFFFFFFu)) = 0u;
    # We surround it with the verify probe (print once before any zero) and the
    # axis-mask gated write. The "if (velzero_on) { static const uint32_t VEL_OFF[3]..."
    # header line is preserved.

    old = (
        b'                    if (velzero_on) {' + CRLF
        + b'                        static const uint32_t VEL_OFF[3] = { 0x80090EA0u + 0x24u, 0x80090EA0u + 0x28u, 0x80090EA0u + 0x2Cu };' + CRLF
        + b'                        for (int vi = 0; vi < 3; vi++) *(uint32_t*)(rdram + (VEL_OFF[vi] & 0x1FFFFFFFu)) = 0u;' + CRLF
        + b'                    }' + CRLF
    )
    new = (
        b'                    if (velzero_on) {' + CRLF
        + b'                        static const uint32_t VEL_OFF[3] = { 0x80090EA0u + 0x24u, 0x80090EA0u + 0x28u, 0x80090EA0u + 0x2Cu };' + CRLF
        + b'                        // One-shot [vel-verify] probe: print the bytes at these offsets BEFORE we zero them.' + CRLF
        + b'                        // If they read as plausible velocity (modest finite float values, not NaN/sentinel), the' + CRLF
        + b'                        // offset assumption holds; if they read as garbage or another struct field we misdiagnosed,' + CRLF
        + b'                        // the print surfaces that FAITHFULLY (no silent field corruption). Remove this once verified.' + CRLF
        + b'                        static int velverify_n = 0;' + CRLF
        + b'                        if (velverify_n++ == 0) {' + CRLF
        + b'                            static const char* VEL_NAME[3] = { "vel.x+0x24", "vel.y+0x28", "vel.z+0x2C" };' + CRLF
        + b'                            for (int vi = 0; vi < 3; vi++) {' + CRLF
        + b'                                uint32_t cur = *(uint32_t*)(rdram + (VEL_OFF[vi] & 0x1FFFFFFFu));' + CRLF
        + b'                                printf("[vel-verify] cam.%s = 0x%08X (float %g)%s\n", VEL_NAME[vi], cur, (double)*(float*)&cur,' + CRLF
        + b'                                       (cur & 0x7F800000u) == 0x7F800000u ? "  <<< (NaN, suspect)" : "");' + CRLF
        + b'                            }' + CRLF
        + b'                            fflush(stdout);' + CRLF
        + b'                        }' + CRLF
        + b'                        // Axis mask (bisective knob). Default XYZ. Set XG2_CAMANCHOR2_YONLY=1 to zero only Y,' + CRLF
        + b'                        // so we can isolate "is the dip purely vertical, or does horizontal jitter also persist?".' + CRLF
        + b'                        static int vel_axis_mask = -1;' + CRLF
        + b'                        if (vel_axis_mask < 0) vel_axis_mask = getenv("XG2_CAMANCHOR2_YONLY") ? 1 /*Y only*/ : 7 /*XYZ*/;' + CRLF
        + b'                        for (int vi = 0; vi < 3; vi++) {' + CRLF
        + b'                            if ((vel_axis_mask >> vi) & 1) *(uint32_t*)(rdram + (VEL_OFF[vi] & 0x1FFFFFFFu)) = 0u;' + CRLF
        + b'                        }' + CRLF
        + b'                        // Throttled counter: every 60th override fire, print how many writes we did in the last batch.' + CRLF
        + b'                        static int vn = 0; if ((++vn % 60) == 0) { printf("[vel-zero] %d writes since last batch (axis_mask=0x%X phase==0)\n", 60, vel_axis_mask); fflush(stdout); }' + CRLF
        + b'                    }' + CRLF
    )
    d = must_replace(d, old, new, "E: vel-verify probe + axis mask + write counter")

    # ----------- EDIT-F: phase gate on the override predicate ---------------
    # The OVERRIDE block was:
    #   if (anchor && a0 == 0x80090FECu && g_player_tri >= 0 && arrivedTri >= 0)
    # Add && R(0x80181E48) == 0u so the entire feature is inert on phase 2/3/4.
    # The `R` lambda is in scope (declared at the top of xg2_collhit) and matches
    # the established convention used by the [dip-hunt] probe in the same fn.

    old = (
        b'        if (anchor && a0 == 0x80090FECu && g_player_tri >= 0 && arrivedTri >= 0) {' + CRLF
    )
    new = (
        b'        // Phase gate: only run the override (and velocity-zero) during RACING (phase 0). Attract-mode' + CRLF
        + b'        // cinematics (phase 2 fly-around, phase 3+ demos) deliberately put the camera where dist/height/rail' + CRLF
        + b'        // disagree with the bike; without this gate, the override would mis-trigger and corrupt the cinematic.' + CRLF
        + b'        if (anchor && a0 == 0x80090FECu && g_player_tri >= 0 && arrivedTri >= 0 && R(0x80181E48) == 0u) {' + CRLF
    )
    d = must_replace(d, old, new, "F: phase gate on override (racing only)")

    write(d)
    sz1 = len(d)
    print(f"FILE SIZE: {sz0} -> {sz1} (delta {sz1-sz0:+d} bytes)")

    # Verify counts
    with open(PATH, "rb") as f:
        d = f.read()

    checks = [
        ("[vel-verify] printf substring",           b"[vel-verify]"),
        ("VEL_NAME definition",                     b"VEL_NAME[3]"),
        ("vel_axis_mask env knob",                  b"vel_axis_mask"),
        ("XG2_CAMANCHOR2_YONLY env trie",            b"XG2_CAMANCHOR2_YONLY"),
        ("[vel-zero] batch counter printf",          b"[vel-zero]"),
        ("phase gate R(0x80181E48) == 0u on override", b"R(0x80181E48) == 0u"),
        ("phase-gate comment (inert on phase 2/3/4)", b"deliberately put the camera"),
    ]
    print("\nverify counts:")
    all_ok = True
    for label, needle in checks:
        n = d.count(needle)
        ok = "ok" if n >= 1 else "FAIL"
        if n < 1: all_ok = False
        print(f"  [{ok}] {label}: {n}")

    if not all_ok:
        print("VERIFY FAILED")
        sys.exit(4)
    print("\nAll verify counts present. Patch applied cleanly.")

if __name__ == "__main__":
    main()
