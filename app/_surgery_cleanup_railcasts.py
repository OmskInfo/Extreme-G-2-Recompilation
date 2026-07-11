#!/usr/bin/env python3
"""Cosmetic cleanup of the rail-id patch in app/main.cpp.

Two cleanups based on code review:
1. Drop the redundant outer `(uint16_t)` cast on the 4 halfword reads --
   they should match the existing triflag-capture style at line ~1427:
       g_player_triflag = *(uint16_t*)(rdram + (((triAddr + 0x16) & 0x1FFFFFFF) ^ 2));
   with no outer cast.
2. Add a one-line comment after the g_bike_rail0/1 declaration explaining
   the staleness invariant (safe to read throughout the frame).

rb'...' raw byte literals are used so backslash escapes are uninterpreted.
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

# Cleanup 1: drop redundant outer (uint16_t)* cast. 4 sites.
must_replace(
    rb"""        g_bike_rail0 = (uint16_t)*(uint16_t*)(rdram + (((a0 + 0x84u) & 0x1FFFFFFFu) ^ 2));""" + NL,
    rb"""        g_bike_rail0 = *(uint16_t*)(rdram + (((a0 + 0x84u) & 0x1FFFFFFFu) ^ 2));""" + NL,
    "C1a: drop outer cast on g_bike_rail0 capture"
)
must_replace(
    rb"""        g_bike_rail1 = (uint16_t)*(uint16_t*)(rdram + (((a0 + 0x86u) & 0x1FFFFFFFu) ^ 2));""" + NL,
    rb"""        g_bike_rail1 = *(uint16_t*)(rdram + (((a0 + 0x86u) & 0x1FFFFFFFu) ^ 2));""" + NL,
    "C1b: drop outer cast on g_bike_rail1 capture"
)
must_replace(
    rb"""                uint16_t camRail0 = (uint16_t)*(uint16_t*)(rdram + (((a0 + 0x84u) & 0x1FFFFFFFu) ^ 2));""" + NL,
    rb"""                uint16_t camRail0 = *(uint16_t*)(rdram + (((a0 + 0x84u) & 0x1FFFFFFFu) ^ 2));""" + NL,
    "C1c: drop outer cast on camRail0 read"
)
must_replace(
    rb"""                uint16_t camRail1 = (uint16_t)*(uint16_t*)(rdram + (((a0 + 0x86u) & 0x1FFFFFFFu) ^ 2));""" + NL,
    rb"""                uint16_t camRail1 = *(uint16_t*)(rdram + (((a0 + 0x86u) & 0x1FFFFFFFu) ^ 2));""" + NL,
    "C1d: drop outer cast on camRail1 read"
)

# Cleanup 2: add a one-line staleness comment on the bike rail-id statics.
must_replace(
    rb"""    static uint16_t g_bike_rail0 = 0, g_bike_rail1 = 0;     """ + rb"""// bike's rail-id halfwords (+0x84/+0x86)""" + NL,
    rb"""    static uint16_t g_bike_rail0 = 0, g_bike_rail1 = 0;     """ + rb"""// bike's rail-id halfwords (+0x84/+0x86); valid for the whole frame after the bike's func_800F0600 runs""" + NL,
    "C2: staleness comment on g_bike_rail0/1"
)

with open(PATH, "wb") as f:
    f.write(data)

print("FILE SIZE: " + str(len(orig)) + " -> " + str(len(data)) +
      " (delta " + ("+" if len(data) >= len(orig) else "-") +
      str(abs(len(data) - len(orig))) + " bytes)")
for c in changes:
    print("CHANGED:", c)
print()
print("VERIFY (should each be 1 occurrence of the cleaned form):")
for probe in (
    b"g_bike_rail0 = (uint16_t)*",  # should be 0 (cast dropped)
    b"g_bike_rail0 = *(uint16_t*)",  # should be 1
    b"camRail0 = (uint16_t)*",      # should be 0
    b"camRail0 = *(uint16_t*)",      # should be 1
):
    print("  " + repr(probe) + ": " + str(data.count(probe)))
