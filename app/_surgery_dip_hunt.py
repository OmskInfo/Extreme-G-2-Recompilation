#!/usr/bin/env python3
"""Add the [dip-hunt] probe to xg2_collhit -- always-on, throttled diagnostic
that catches the X-bridge EXIT same-height cross-edge query pattern.

The probe runs in phase=0 (racing) on every camera func_800F0600 call where
|arrivedTri - g_player_tri| > 15 AND |camSegY - bikeSegY| < 150u. Throttled
to every 10th qualifying call. Prints camera + bike rail pairs, eye Y, bike Y,
and wrongRail bool so we can correlate with [camanchor] output:
  - if [dip-hunt] fires AND wrongRail=true AND eyeY is still below bikeY,
    the override's arg rewrite didn't propagate (downstream re-derives from
    a value we didn't touch).
  - if [dip-hunt] fires AND wrongRail=false, hypothesis #1 was wrong — the
    rails ACTUALLY differ here but the test misses them somehow (e.g.
    halfwords at the wrong offset for our recomp).

rb'...' raw byte literals are used so \\n inside C printf format strings stays
2 bytes (backslash + n), matching the file byte-for-byte. CRLF line endings.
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

# Insert the [dip-hunt] probe block RIGHT BEFORE the existing CAMERA-RAIL ANCHOR
# block so we can correlate: [dip-hunt] fires when the camera query matches the
# cross-edge scenario; the [camanchor] (anchor block) immediately after tells us
# whether the override triggered.
must_replace(
    rb"""    // CAMERA-RAIL ANCHOR (XG2_CAMANCHOR): the camera's collision (a0=0x80090FEC) walks the ribbon route""" + NL,
    rb"""    // [dip-hunt] PROBE -- always-on, throttled (XG2_CAMANCHOR / XG2_HUNT NOT required).
    // In phase==0 (racing) catch the X-bridge EXIT cross-edge scenario: camera walker landed
    // on a segment FAR from the bike by INDEX (>15) but at SIMILAR height (<150u). This is
    // the geometric signature of the residual camera dip at the EXIT. Fires whether or not
    // the XG2_CAMANCHOR override also triggers, so we can correlate with [camanchor]:
    //  - wrongRail=true + eyeY << bikeY  ->  override fired but its arg rewrite didn't
    //                                       propagate (downstream re-derives from a value
    //                                       we didn't touch -- multi-frame eye-spring inertia
    //                                       or a 4th arg we missed).
    //  - wrongRail=false + eyeY << bikeY ->  rails ACTUALLY match at EXIT -- hypothesis #1
    //                                       was right (parallel-merge sharing rail-id)
    //                                       and we need a topology or Y-clamp fallback.
    // Throttled: every 10th qualifying call. Always-on (not env-gated) until the EXIT
    // dip is fully resolved; comment out later as part of release hygiene.
    {
        static std::atomic<unsigned> dh_n{0};
        if (a0 == 0x80090FECu && g_player_tri >= 0 && arrivedTri >= 0) {
            uint32_t dh_phase = *(uint32_t*)(rdram + (0x80181E48u & 0x1FFFFFFF));
            if (dh_phase == 0u) {
                int idxDelta = (int)arrivedTri - (int)g_player_tri;
                int absIdx = idxDelta < 0 ? -idxDelta : idxDelta;
                if (absIdx > 15) {
                    float camSegY  = (float)*(int32_t*)(rdram + ((triAddr + 4) & 0x1FFFFFFF));
                    float bikeSegY = (float)*(int32_t*)(rdram + ((mesh + (uint32_t)g_player_tri*0x38u + 4) & 0x1FFFFFFF));
                    float dy = camSegY - bikeSegY;
                    if (fabsf(dy) < 150.0f) {
                        uint16_t camR0 = *(uint16_t*)(rdram + (((a0 + 0x84u) & 0x1FFFFFFFu) ^ 2));
                        uint16_t camR1 = *(uint16_t*)(rdram + (((a0 + 0x86u) & 0x1FFFFFFFu) ^ 2));
                        float eyeY  = FF(0x80090EA0u + 4);
                        float bikeY = FF(0x80170880u + 4);
                        bool wrongR = (camR0 != g_bike_rail0) || (camR1 != g_bike_rail1);
                        if ((dh_n.fetch_add(1, std::memory_order_relaxed) % 10) == 0) {
                            printf("[dip-hunt] camSeg=%d bikeSeg=%d dy=%.0f camRail=%u/%u bikeRail=%u/%u eyeY=%.0f bikeY=%.0f wrongRail=%d\n",
                                   arrivedTri, (int)g_player_tri, dy,
                                   (unsigned)camR0, (unsigned)camR1,
                                   (unsigned)g_bike_rail0, (unsigned)g_bike_rail1,
                                   eyeY, bikeY, (int)wrongR);
                            fflush(stdout);
                        }
                    }
                }
            }
        }
    }
    // CAMERA-RAIL ANCHOR (XG2_CAMANCHOR): the camera's collision (a0=0x80090FEC) walks the ribbon route""" + NL,
    "G: [dip-hunt] probe"
)

with open(PATH, "wb") as f:
    f.write(data)

print("FILE SIZE: " + str(len(orig)) + " -> " + str(len(data)) +
      " (delta +" + str(len(data) - len(orig)) + " bytes)")
for c in changes:
    print("CHANGED:", c)
print()
print("VERIFY (each >= 1):")
for sym in (b"[dip-hunt]", b"dh_phase == 0", b"wrongRail=", b"camSeg=%d bikeSeg=%d"):
    print("  " + sym.decode() + ": " + str(data.count(sym)))
