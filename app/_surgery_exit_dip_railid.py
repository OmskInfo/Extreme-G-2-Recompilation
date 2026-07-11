#!/usr/bin/env python3
"""Surgical patch: add the (3) RAIL-ID MISMATCH test to xg2_collhit's
XG2_CAMANCHOR override in app/main.cpp. Catches the residual X-bridge EXIT
camera dip where distance<2500 AND |camSegY-bikeSegY|<150 but the camera
is on a different rail (cross-edge flicker).

Six sequential byte-level replacements, each guarded by an exact uniqueness
check. Self-contained -- run once and verify with the grep at the end.

Notes on byte escaping:
- Every `rb'...'` below is a RAW byte literal. Backslash escapes are NEVER
  interpreted, so the literal "\n" inside a C source line stays as 2 bytes
  (backslash + n) in the matcher -- matching the C source byte-for-byte.
- Plain `b'...'` byte literals would interpret `\n` as a LF byte (1 char),
  which would FAIL to match the C source's `\n` (2 chars: `\` + `n`).
- All line endings appended via b"\r\n" (CRLF, verified for app/main.cpp).
"""
import sys

PATH = r"app\main.cpp"
NL = b"\r\n"

with open(PATH, "rb") as f:
    data = f.read()
orig = data
changes = []

def must_replace(old, new, label):
    global data
    cnt = data.count(old)
    if cnt != 1:
        print("FAIL [" + label + "]: oldString matches " + str(cnt) + " times (need 1). Aborting.",
              file=sys.stderr)
        sys.exit(2)
    data = data.replace(old, new, 1)
    changes.append(label)

# A) Add rail-id static locals next to g_bike_s2/s3/s4.
must_replace(
    rb"""    static uint32_t g_bike_s2 = 0, g_bike_s3 = 0, g_bike_s4 = 0;""" + NL,
    rb"""    static uint32_t g_bike_s2 = 0, g_bike_s3 = 0, g_bike_s4 = 0;""" + NL +
    rb"""    static uint16_t g_bike_rail0 = 0, g_bike_rail1 = 0;     """ +
    rb"""// bike's rail-id halfwords (+0x84/+0x86)""" + NL,
    "A: rail-id static locals"
)

# B) Capture rail-ids inside the bike-call branch (last 2 lines of the if-block).
must_replace(
    rb"""        g_bike_s4 = *(uint32_t*)(rdram + ((uint32_t)(ctx->r29 + 0x10) & 0x1FFFFFFF));""" + NL +
    rb"""    }""" + NL,
    rb"""        g_bike_s4 = *(uint32_t*)(rdram + ((uint32_t)(ctx->r29 + 0x10) & 0x1FFFFFFF));""" + NL +
    rb"""        g_bike_rail0 = (uint16_t)*(uint16_t*)(rdram + (((a0 + 0x84u) & 0x1FFFFFFFu) ^ 2));""" + NL +
    rb"""        g_bike_rail1 = (uint16_t)*(uint16_t*)(rdram + (((a0 + 0x86u) & 0x1FFFFFFFu) ^ 2));""" + NL +
    rb"""    }""" + NL,
    "B: rail-id capture (bike branch)"
)

# C) Header comment: "Two failure modes" -> "Three failure modes".
must_replace(
    rb"""                // Two failure modes, two tests:""" + NL,
    rb"""                // Three failure modes, three tests:""" + NL,
    "C: comment header (Two -> Three)"
)

# D) Insert the (3) RAIL-ID MISMATCH comment block before `float camSegY`.
must_replace(
    rb"""                //      (Loops/ramps have up.y<0.85 and legitimately differ in height -> excluded.)""" + NL +
    rb"""                float camSegY  = Wv(triAddr + 4);""" + NL,
    rb"""                //      (Loops/ramps have up.y<0.85 and legitimately differ in height -> excluded.)""" + NL +
    rb"""                //  (3) RAIL-ID MISMATCH (NEW): camera's collision-state rail-id halfwords (+0x84/+0x86)""" + NL +
    rb"""                //      disagree with the bike's read this frame. Cleaner than (2) for the SAME-height""" + NL +
    rb"""                //      cross-edge case -- e.g. X-bridge EXIT where Y-gap <150 but rails diverge.""" + NL +
    rb"""                float camSegY  = Wv(triAddr + 4);""" + NL,
    "D: (3) RAIL-ID comment block"
)

# E) Read camera rail-ids, define wrongRail, OR-into the if-condition.
must_replace(
    rb"""                bool wrongEdge = (upy > 0.85f) && (fabsf(camSegY - bikeSegY) > 150.0f);""" + NL +
    rb"""                if ((dist > 2500.0f || wrongEdge) && g_bike_s2 && g_bike_s3 && g_bike_s4) {""" + NL,
    rb"""                bool wrongEdge = (upy > 0.85f) && (fabsf(camSegY - bikeSegY) > 150.0f);""" + NL +
    rb"""                uint16_t camRail0 = (uint16_t)*(uint16_t*)(rdram + (((a0 + 0x84u) & 0x1FFFFFFFu) ^ 2));""" + NL +
    rb"""                uint16_t camRail1 = (uint16_t)*(uint16_t*)(rdram + (((a0 + 0x86u) & 0x1FFFFFFFu) ^ 2));""" + NL +
    rb"""                bool wrongRail = (camRail0 != g_bike_rail0) || (camRail1 != g_bike_rail1);""" + NL +
    rb"""                if ((dist > 2500.0f || wrongEdge || wrongRail) && g_bike_s2 && g_bike_s3 && g_bike_s4) {""" + NL,
    "E: wrongRail + OR-into if-condition"
)

# F) Update printf to show which test fired (dist/edge/rail/...) and the rail-ids.
# Old format string contains the C escape "\n" (\ + n, 2 bytes); using a RAW byte literal
# (rb'...') preserves the backslash+n byte sequence verbatim -- otherwise Python would
# collapse it to LF (1 byte) and the match would fail.
must_replace(
    rb"""                        printf("[camanchor] camSeg %d is %.0fu away -> use bike triangle (segs @%08X/%08X/%08X)\n",""" + NL +
    rb"""                               arrivedTri, dist, g_bike_s2, g_bike_s3, g_bike_s4); fflush(stdout);""" + NL,
    rb"""                        const char* why = wrongRail ? (dist > 2500.0f ? "rail+far" : (wrongEdge ? "rail+edge" : "rail"))""" + NL +
    rb"""                                          : (dist > 2500.0f ? "dist" : "edge");""" + NL +
    rb"""                        printf("[camanchor] %s camSeg=%d dist=%.0f camRail=%u/%u bikeRail=%u/%u -> use bike tri @%08X/%08X/%08X\n",""" + NL +
    rb"""                               why, arrivedTri, dist, (unsigned)camRail0, (unsigned)camRail1,""" + NL +
    rb"""                               (unsigned)g_bike_rail0, (unsigned)g_bike_rail1,""" + NL +
    rb"""                               g_bike_s2, g_bike_s3, g_bike_s4); fflush(stdout);""" + NL,
    "F: updated printf (test reason + rail ids)"
)

with open(PATH, "wb") as f:
    f.write(data)

print("FILE SIZE: " + str(len(orig)) + " -> " + str(len(data)) +
      " (delta " + ("+" if len(data) >= len(orig) else "") + str(len(data) - len(orig)) + " bytes)")
for c in changes:
    print("CHANGED:", c)
print()
print("VERIFY (each >= 1):")
for sym in ("g_bike_rail0", "g_bike_rail1", "wrongRail", "camRail0", "camRail1", "Three failure modes"):
    print("  " + sym + ": " + str(data.count(sym.encode("ascii"))))
