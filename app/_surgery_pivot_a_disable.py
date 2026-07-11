#!/usr/bin/env python3
"""
PIVOT-A A/B test: hard-disable the XG2_CAMANCHOR override.

DIAGNOSIS (from prior A/B test, vel-zero OFF):
The override rewrites ctx->r6, ctx->r7, and sp+0x10 (=func_800F0600's
arg2/arg3/sp+0x10) to the BIKE's triangle but does NOT touch arg1 (the
camera's query position). func_800F0600's collision response computes an
edge-pushout to snap the camera's query onto the available triangle plane.
When camera and bike are far apart on cross-edges, the pushout is huge --
producing 20,000+ unit planar displacements that get propagated to
func_80097F10's chase-cam spring `want`. The spring then converges the
eye to those absurd coords.

This script hard-disables the override so the user can A/B-test:
  - Does the camera now track correctly (no overshoot, no far-behind)?
  - Does the X-bridge EXIT dip *return* (proving the override WAS the only
    fix that suppressed it)?

If dip returns: override is necessary for dip fix, but its planar-projection
side-effect is mis-architected. Next iteration would replace it with:
  PIVOT-B (topology check driving the override) -- less aggressive override
  PIVOT-C (Y-clamp at func_80097F10 exit)   -- direct eye.Y enforcement
OR: keep the override but ALSO modify arg1 (clamp the query point to be
inside the bike's triangle) to avoid the projection explosion.

Single-byte-level substitution in app/main.cpp xg2_collhit:
    static bool anchor = getenv("XG2_CAMANCHOR") != nullptr;
becomes:
    static bool anchor = false;  // PIVOT-A: disabled for A/B test
"""

import sys

PATH = "app" + "\\" + "main.cpp"
CRLF = b"\r\n"

def main():
    d = open(PATH, "rb").read()
    sz0 = len(d)
    print(f"FILE SIZE: {sz0}")

    old = (
        b'        static bool anchor = getenv("XG2_CAMANCHOR") != nullptr;'
        b'  // surface-arg override (the working fix)'
        + CRLF
    )
    new = (
        b'        // PIVOT-A: hard-disable the surface-arg override to A/B-test root-cause diagnosis.'
        b'  The override rewrites arg2/arg3 with the bike\'s triangle while leaving arg1 (camera query'
        b' position) untouched, which causes func_800F0600\'s edge-pushout math to project the camera'
        b' onto a far-distant plane, producing 20,000+ unit planar displacements that poison'
        b' func_80097F10\'s spring `want`. A/B-test: if camera now tracks correctly with override OFF,'
        b' this hypothesis is confirmed. Next iteration: PIVOT-B (topology) or PIVOT-C (Y-clamp at'
        b' func_80097F10 exit) that don\'t have this side effect.'
        + CRLF
        + b'        static bool anchor = false;  // was: getenv("XG2_CAMANCHOR") != nullptr;'
        + CRLF
    )
    n = d.count(old)
    if n != 1:
        print(f"FAIL pattern matches {n} places (expected 1)")
        sys.exit(2)
    print(f"CHANGED [PIVOT-A: anchor=false] ok ({len(new)-len(old):+d} bytes, {n} match)")
    d = d.replace(old, new)

    open(PATH, "wb").write(d)
    sz1 = len(d)
    print(f"FILE SIZE: {sz0} -> {sz1} (delta {sz1-sz0:+d} bytes)")

    d2 = open(PATH, "rb").read()
    checks = [
        (b'static bool anchor = false;  // was:', 1, "PIVOT-A literal anchor=false"),
        (b'static bool anchor = getenv("XG2_CAMANCHOR") != nullptr;', 0, "old uncontrolled anchor line (should be 0)"),
        (b'PIVOT-A: hard-disable the surface-arg override', 1, "PIVOT-A explanatory comment"),
        (b'velzero_on = getenv("XG2_CAMANCHOR2")', 1, "velzero flag untouched (still env-gated, for future tests)"),
        (b'use bike tri @%08X/%08X/%08X\\n', 1, "[camanchor] printf still in source (gated, will not fire)"),
    ]
    print("\nverify counts:")
    all_ok = True
    for needle, want, label in checks:
        got = d2.count(needle)
        ok = "ok" if got == want else "FAIL"
        if got != want: all_ok = False
        print(f"  [{ok}] {label}: got {got}, want {want}")
    if not all_ok:
        sys.exit(3)
    print("\nPIVOT-A applied cleanly. Override hard-disabled.")

if __name__ == "__main__":
    main()
