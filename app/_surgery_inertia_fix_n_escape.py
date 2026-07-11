#!/usr/bin/env python3
"""
Fix-up for the botched _surgery_inertia_review_fixes.py run.

The bug: in Python b-strings, `\n` produces a 1-byte LF (0x0a) — but I wanted
the 2-byte C escape `\\n` (backslash + 'n') that C parses as a newline inside
a string literal. The PF's `printf("[vel-verify] ...%s\n", ...)` got serialized
to disk with a real LF inside the string literal — so the C compiler sees an
unterminated string at that LF and fails with "missing terminating " character".

This script does 2 surgical substitutions of the corrupt bytes back to the
correct ones:

 1) `%s\n", VEL_NAME[vi]`   (LF byte)    ->  `%s\\n", VEL_NAME[vi]` (bksl-n)
 2) `(axis_mask=... phase==0)\n", 60`     ->  `(axis_mask=... phase==0)\\n", 60`

Byte-exact and unique in the file. Both substitutions are +1 byte each (LF
replaced with 2 bytes: 0x5c 0x6e).
"""

import sys

PATH = "app" + "\\" + "main.cpp"

def main():
    d = open(PATH, "rb").read()
    sz0 = len(d)
    print(f"FILE SIZE: {sz0}")

    # EDIT-1: [vel-verify] printf. LF byte inside the format string.
    # The byte sequence we look for:
    #   "%s" + 0x0a (LF) + '"', VEL_NAME[vi]'
    # We replace 0x0a (1 byte) with 0x5c 0x6e (2 bytes: \\n).
    # Net change: +1 byte.
    old1 = b'%s\n", VEL_NAME[vi]'
    new1 = b'%s\\n", VEL_NAME[vi]'
    n1 = d.count(old1)
    if n1 != 1:
        print(f"FAIL [EDIT-1] pattern matches {n1} places (expected 1)")
        # Help diagnose: print byte context around the [vel-verify] string.
        idx = d.find(b'[vel-verify]')
        if idx >= 0:
            print(f"  [vel-verify] header at offset {idx}")
            print("  bytes around it (hex + printable):")
            chunk = d[idx: idx + 200]
            print(f"    hex:   {chunk.hex()}")
            print(f"    print: {chunk!r}")
        sys.exit(2)
    print(f"CHANGED [EDIT-1: vel-verify printf] ok (+1 byte, {n1} match)")
    d = d.replace(old1, new1)

    # EDIT-2: [vel-zero] batch counter printf. Same bug class.
    old2 = b'(axis_mask=0x%X phase==0)\n", 60'
    new2 = b'(axis_mask=0x%X phase==0)\\n", 60'
    n2 = d.count(old2)
    if n2 != 1:
        print(f"FAIL [EDIT-2] pattern matches {n2} places (expected 1)")
        idx = d.find(b'[vel-zero]')
        if idx >= 0:
            print(f"  [vel-zero] header at offset {idx}")
            chunk = d[idx: idx + 200]
            print(f"    hex:   {chunk.hex()}")
            print(f"    print: {chunk!r}")
        sys.exit(2)
    print(f"CHANGED [EDIT-2: vel-zero counter] ok (+1 byte, {n2} match)")
    d = d.replace(old2, new2)

    open(PATH, "wb").write(d)
    sz1 = len(d)
    print(f"FILE SIZE: {sz0} -> {sz1} (delta {sz1-sz0:+d} bytes)")

    # Final verify: 2 of each in the rewritten file (original counts: 0)
    d2 = open(PATH, "rb").read()
    checks = [
        (b'%s\\n", VEL_NAME[vi]',              1, "[vel-verify] format uses \\n escape"),
        (b'(axis_mask=0x%X phase==0)\\n", 60',  1, "[vel-zero] format uses \\n escape"),
        (b'%s\n", VEL_NAME[vi]',                0, "[vel-verify] still has corrupt LF (should be 0)"),
        (b'(axis_mask=0x%X phase==0)\n", 60',   0, "[vel-zero] still has corrupt LF (should be 0)"),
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
    print("\nFix-up applied cleanly.")

if __name__ == "__main__":
    main()
