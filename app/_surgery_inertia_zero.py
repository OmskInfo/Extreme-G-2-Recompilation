#!/usr/bin/env python3
"""
Velocity-retard fallback for the X-bridge EXIT residual camera dip.

Diagnosis path:
  - Wrong-rail override (camanchor) DOES fire on cross-edge (proven: camRail=5/0
    vs bikeRail=0/5 in the 5 [camanchor] rail-test anchors from the last drive).
  - User reports visible dip persists for several frames after the surface flip.
  - func_80097F10's spring integrator (line 1104: "vel += (want-eye)*0.043;
    eye += vel; vel *= 0.8") carries a velocity accumulated over prior frames
    when the camera was anchored to the wrong surface. Even after our
    surface-triangle overwrite, eye += vel pulls the eye toward the previously
    wrong destination for ~3-5 frames.

Fix (this script):
  - In xg2_collhit, when the override fires, zero the chase camera's velocity
    scalars (eye.vel.{xyz}) at 0x80090EA0 + 0x24/+0x28/+0x2C. Layout per the
    cam_good[] constant in xg2_force_racer (eye +0/+4/+8, target +0xC/+10/+14,
    up +0x18/+1C/+20, vel +0x24/+0x28/+0x2C).
  - Default OFF (orthogonal env XG2_CAMANCHOR2=1 enables it) so we can bisect
    between the surface-override fix and the inertia fix.

4 byte-level surgeries, CRLF-aware (file uses \\r\\n line endings):

  EDIT-A: declare velzero_on as the XG2_CAMANCHOR2 env gate (after the anchor
          gate).
  EDIT-B: after g_anchor_fired=1, conditionally write 0u to 3 velocity floats.
  EDIT-C: extend the [camanchor] printf format with vel0=%d.
  EDIT-D: pass velzero_on ? 1 : 0 as the vel0 arg to printf.

Uses raw-byte literals so any \\n in C-string literals is preserved verbatim.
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

    # ----------- EDIT-A: declare velzero_on env gate -------------------------
    # Unique: the only place we declare `static bool anchor = getenv("XG2_CAMANCHOR")`.
    old = (b"        static bool anchor = getenv(\"XG2_CAMANCHOR\") != nullptr;  // surface-arg override (the working fix)"
           + CRLF)
    new = (b"        static bool anchor = getenv(\"XG2_CAMANCHOR\") != nullptr;  // surface-arg override (the working fix)"
           + CRLF
           + b"        static bool velzero_on = getenv(\"XG2_CAMANCHOR2\") != nullptr;  // velocity-retard (idle-the-spring) fallback; default OFF, opt-in for bisective testing"
           + CRLF)
    d = must_replace(d, old, new, "A: velzero_on env gate")

    # ----------- EDIT-B: zero the eye.vel.{xyz} when override fires -----------
    # Unique: the only place we set `g_anchor_fired = 1;` followed by `static int an = 0; if (an++ < 8)`.
    old = (b"                    g_anchor_fired = 1;"
           + CRLF
           + b"                    static int an = 0; if (an++ < 8) {"
           + CRLF)
    new = (b"                    g_anchor_fired = 1;"
           + CRLF
           + b"                    // Multi-frame inertia fallback (XG2_CAMANCHOR2=1): zero the chase camera"
           + CRLF
           + b"                    // velocity scalar so the spring integrator in func_80097F10 -- vel += (want-eye)*0.043;"
           + CRLF
           + b"                    // eye += vel; vel *= 0.8 (per xg2_force_racer cam_good[] at lines ~1112-1129) --"
           + CRLF
           + b"                    // cannot carry the dip forward across frames. The spring wrote a velocity toward"
           + CRLF
           + b"                    // the previously-wrong surface for several frames; without this, the dip is"
           + CRLF
           + b"                    // visible for 3-5 frames even after our surface-triangle rewrite. Defaults OFF"
           + CRLF
           + b"                    // (XG2_CAMANCHOR2 must be set) so the two fixes can be bisected independently."
           + CRLF
           + b"                    if (velzero_on) {"
           + CRLF
           + b"                        static const uint32_t VEL_OFF[3] = { 0x80090EA0u + 0x24u, 0x80090EA0u + 0x28u, 0x80090EA0u + 0x2Cu };"
           + CRLF
           + b"                        for (int vi = 0; vi < 3; vi++) *(uint32_t*)(rdram + (VEL_OFF[vi] & 0x1FFFFFFFu)) = 0u;"
           + CRLF
           + b"                    }"
           + CRLF
           + b"                    static int an = 0; if (an++ < 8) {"
           + CRLF)
    d = must_replace(d, old, new, "B: velocity-zero block")

    # ----------- EDIT-C: extend [camanchor] printf format with vel0=%d -------
    # Unique: the printf format string with camRail/bikeRail + "use bike tri @".
    old = (b"                        printf(\"[camanchor] %s camSeg=%d dist=%.0f camRail=%u/%u bikeRail=%u/%u -> use bike tri @%08X/%08X/%08X\\n\","
           + CRLF)
    new = (b"                        printf(\"[camanchor] %s camSeg=%d dist=%.0f camRail=%u/%u bikeRail=%u/%u vel0=%d -> use bike tri @%08X/%08X/%08X\\n\","
           + CRLF)
    d = must_replace(d, old, new, "C: printf format add vel0=")

    # ----------- EDIT-D: pass velzero_on ? 1 : 0 to printf -------------------
    # Unique: the printf arg list with camRail0/camRail1 + bikeRail0/bikeRail1 + bike tri %08X's.
    old = (b"                               why, arrivedTri, dist, (unsigned)camRail0, (unsigned)camRail1,"
           + CRLF
           + b"                               (unsigned)g_bike_rail0, (unsigned)g_bike_rail1,"
           + CRLF
           + b"                               g_bike_s2, g_bike_s3, g_bike_s4); fflush(stdout);"
           + CRLF)
    new = (b"                               why, arrivedTri, dist, (unsigned)camRail0, (unsigned)camRail1,"
           + CRLF
           + b"                               (unsigned)g_bike_rail0, (unsigned)g_bike_rail1,"
           + CRLF
           + b"                               velzero_on ? 1 : 0,"
           + CRLF
           + b"                               g_bike_s2, g_bike_s3, g_bike_s4); fflush(stdout);"
           + CRLF)
    d = must_replace(d, old, new, "D: printf args add velzero_on ? 1 : 0")

    write(d)
    sz1 = len(d)
    print(f"FILE SIZE: {sz0} -> {sz1} (delta {sz1-sz0:+d} bytes)")

    # ----------- verify counts ----------------------------------------------
    # count expectations:
    #   XG2_CAMANCHOR2 occurrence: 2 (1 in env-gate line, 1 in comment block B)
    #   0x80090EA0u + 0x24u (vel .X): 1
    #   0x80090EA0u + 0x28u (vel .Y): 1
    #   0x80090EA0u + 0x2Cu (vel .Z): 1
    #   vel0=%d in format string: 1
    #   velzero_on ? 1 : 0 in arg list: 1
    #   vel = 0 / velzero / "Multi-frame inertia fallback" block: 1 (just the getenv("XG2_CAMANCHOR2") env-gate was first added, then the velocity-zero block)

    # re-read to verify (in case write did something unexpected)
    with open(PATH, "rb") as f:
        d = f.read()

    checks = [
        ("getenv(\"XG2_CAMANCHOR2\") != nullptr (env gate)", b"getenv(\"XG2_CAMANCHOR2\") != nullptr"),
        ("vel .X offset 0x80090EA0+0x24u",                  b"0x80090EA0u + 0x24u"),
        ("vel .Y offset 0x80090EA0+0x28u",                  b"0x80090EA0u + 0x28u"),
        ("vel .Z offset 0x80090EA0u + 0x2Cu",               b"0x80090EA0u + 0x2Cu"),
        ("vel0=%d in printf format",                        b"vel0=%d"),
        ("velzero_on ? 1 : 0 in printf args",               b"velzero_on ? 1 : 0"),
        ("Multi-frame inertia fallback comment block",       b"Multi-frame inertia fallback"),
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
