#!/usr/bin/env python3
"""
Coefficient pivot: vel *= 0.25 -> vel *= 0.5.

Code-reviewer-minimax-m3 walked the spring math and flagged 0.25 as
UNDER-DAMPED:
  effective per-frame retention = 0.25 (ours) * 0.8 (spring's normal decay) = 0.20
  vs NORMAL spring retention of 0.80
  -> eye still trails the bike on sustained cross-edges, just slower (~1.7u/frame
     of catch-up vs ~3.4u at 0.5).

This script changes the coefficient to 0.5 (effective retention 0.40, much
closer to natural damping) and updates the explanatory comment. If the EXIT
dip reappears with 0.5, tighten back to 0.35 next.

3 byte-level CRLF-aware substitutions in app/main.cpp:

  1) COMMENT: 75%-cut decay (vel *= 0.25)  ->  50%-cut decay (vel *= 0.5)
  2) CODE:    vch * 0.25f                  ->  vch * 0.5f
  3) COMMENT: 25% retention                ->  50% retention

(Tightening guidance "If dip reappears, tighten the factor (0.1)" left as-is;
the next iteration would swap to 0.35 not 0.1 anyway.)
"""

import sys

PATH = "app" + "\\" + "main.cpp"
CRLF = b"\r\n"

def main():
    d = open(PATH, "rb").read()
    sz0 = len(d)
    print(f"FILE SIZE: {sz0}")

    # 3 substitutions, each unique in source.
    edits = [
        (b'75%-cut decay (vel *= 0.25)',          b'50%-cut decay (vel *= 0.5)',       "COMMENT: header"),
        (b'vch * 0.25f',                          b'vch * 0.5f',                       "CODE: read-modify-write"),
        (b'25% retention',                         b'50% retention',                    "COMMENT: explanation"),
    ]
    for old, new, label in edits:
        n = d.count(old)
        if n != 1:
            print(f"FAIL [{label}] matches {n} places (expected 1)")
            sys.exit(2)
        d = d.replace(old, new)
        print(f"CHANGED [{label}] ok (+{len(new)-len(old):+d} bytes, {n} match)")

    open(PATH, "wb").write(d)
    sz1 = len(d)
    print(f"FILE SIZE: {sz0} -> {sz1} (delta {sz1-sz0:+d} bytes)")

    d2 = open(PATH, "rb").read()
    checks = [
        (b'vch * 0.5f',                  1, "new 0.5f code line"),
        (b'vch * 0.25f',                 0, "old 0.25f (should be 0)"),
        (b'50%-cut decay (vel *= 0.5)',  1, "new comment header"),
        (b'75%-cut decay (vel *= 0.25)', 0, "old comment (should be 0)"),
        (b'50% retention',               1, "new retention text"),
        (b'25% retention',               0, "old retention (should be 0)"),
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
    print("\nCoefficient pivot applied cleanly.")

if __name__ == "__main__":
    main()
