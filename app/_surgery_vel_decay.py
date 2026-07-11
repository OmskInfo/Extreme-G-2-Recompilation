#!/usr/bin/env python3
"""
Regression fix: change vel-zero to a 75%-cut decay (vel *= 0.25).

DIAGNOSIS:
Full vel=0 every frame killed func_80097F10's eye-spring momentum. Without
velocity carry-over, the spring's only motion per frame became
    eye += (want-eye) * 0.043
which is pure proportional control with no inertia. On sustained cross-edges
(override firing 1000+ frames), the bike keeps moving but the eye never catches
up -> camera appears to LAG FAR BEHIND the bike indefinitely.

FIX:
Replace `*(uint32_t*)(rdram + ...) = 0u;` with a read-modify-write that
multiplies the existing velocity by 0.25. The cross-edge spike is still killed
(75% reduction per frame) but 25% momentum remains, so the spring can converge
within a few frames. The dip-suppression is slightly weaker than full-zero, but
the multi-frame inertia is also weaker so net effect should be visually clean.

Operates on a single line in app/main.cpp's xg2_collhit, inside the
`if (velzero_on) { ... }` block from the prior surgery. Byte-level CRLF-aware.
"""

import sys

PATH = "app" + "\\" + "main.cpp"
CRLF = b"\r\n"

def main():
    d = open(PATH, "rb").read()
    sz0 = len(d)
    print(f"FILE SIZE: {sz0}")

    # EDIT: single line replacement. The line is byte-exact in the file:
    #                            if ((vel_axis_mask >> vi) & 1) *(uint32_t*)(rdram + (VEL_OFF[vi] & 0x1FFFFFFFu)) = 0u;\r\n
    old = (
        b'                            if ((vel_axis_mask >> vi) & 1) *(uint32_t*)(rdram + (VEL_OFF[vi] & 0x1FFFFFFFu)) = 0u;' + CRLF
    )
    new = (
        b'                            // 75%-cut decay (vel *= 0.25) instead of full zero. Reasoning: full zero destroyed' + CRLF
        + b'                            // the eye-spring\'s momentum, leaving no inertia to catch up to a moving bike on' + CRLF
        + b'                            // sustained cross-edges; eye permanently lagged behind the bike. 25% retention' + CRLF
        + b'                            // preserves enough momentum to converge within a few frames. If dip reappears,' + CRLF
        + b'                            // tighten the factor (0.1) or pivot to (b) Y-clamp at func_80097F10 exit.' + CRLF
        + b'                            if ((vel_axis_mask >> vi) & 1) {' + CRLF
        + b'                                float vch = *(float*)(rdram + (VEL_OFF[vi] & 0x1FFFFFFFu));' + CRLF
        + b'                                *(float*)(rdram + (VEL_OFF[vi] & 0x1FFFFFFFu)) = vch * 0.25f;' + CRLF
        + b'                            }' + CRLF
    )
    n = d.count(old)
    if n != 1:
        print(f"FAIL pattern matches {n} places (expected 1)")
        sys.exit(2)
    print(f"CHANGED [vel-zero -> vel-decay-25] ok ({len(new)-len(old):+d} bytes, {n} match)")
    d = d.replace(old, new)

    open(PATH, "wb").write(d)
    sz1 = len(d)
    print(f"FILE SIZE: {sz0} -> {sz1} (delta {sz1-sz0:+d} bytes)")

    # verify counts
    d2 = open(PATH, "rb").read()
    checks = [
        (b'vch * 0.25f',        1, "the decay constant 0.25f"),
        (b'*(float*)(rdram + (VEL_OFF[vi] & 0x1FFFFFFFu)) = vch * 0.25f', 1, "the decay write"),
        (b'float vch = *(float*)(rdram + (VEL_OFF[vi] & 0x1FFFFFFFu))',    1, "the read"),
        (b'= 0u;',              0, "the old zero-write line (should be 0)"),
        (b'vel-zero -> vel-decay-25'.lower(), 0, "(sanity only - this would never match; just ensures pattern list compiles)"),  # noqa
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
    print("\nPatch applied cleanly.")

if __name__ == "__main__":
    main()
