#!/usr/bin/env python3
"""Move xg2_flycam out of main() + convert goto to if-block. EXACT byte-anchors from probe.

The flycam function is appended INSIDE main() because the previous insert anchor was a string
inside main's body. Cut from `// ============================================================================` (the comment
banner of xg2_flycam) through to right BEFORE `printf("starting runtime ...");` and insert
above `int main(int, char**) {`.

-- fix 2 -- the goto+label in xg2_force_racer crosses the `uint32_t camp = ...` init which C++
disallows. Replace with a plain `if (!g_flycam_active) { ... }` block.
"""
import sys
PATH = r'app\main.cpp'
data = open(PATH, 'rb').read()

# byte offsets confirmed by probe (current state of file)
INT_MAIN_AT     = data.find(b'int main(int, char**) {')
FLYCAM_BANNER   = data.find(b'// ============================================================================\r\n// XG2_FLYCAM')
START_PRINTF    = data.find(b'printf("starting runtime (blocks)...')
assert INT_MAIN_AT > 0 and FLYCAM_BANNER > 0 and START_PRINTF > 0, 'anchors missing'
assert INT_MAIN_AT < FLYCAM_BANNER < START_PRINTF, 'flycam not yet between int main and starting-runtime'

# Slice: from the banner up to but not including the printf line. Keep the printf line
# itself intact at its current position (now after the relocated function).
chunk = data[FLYCAM_BANNER:START_PRINTF]
# Trim trailing CRLFs so the reinsert is tidy at one CRLF.
while chunk.endswith(b'\r\n'):
    chunk = chunk[:-2]

# Insert: chunk + CRLF + (orig from FLYCAM_BANNER..START_PRINTF removed)
new_data  = data[:FLYCAM_BANNER]
new_data += chunk
new_data += b'\r\n'                       # trailing CRLF before re-joining what was right before printf
new_data += data[START_PRINTF:]          # prints line + everything after = body of main() continues
# Now relocate the chunk BEFORE `int main(int, char**) {`
# We want: <chunk>\r\n<data starting at INT_MAIN_AT>
result  = new_data[:INT_MAIN_AT]
result += chunk
result += b'\r\n'
result += new_data[INT_MAIN_AT:]
data = result
print('[OK] fix1: xg2_flycam relocated before int main(...)')

# ---- fix 2: convert goto+label -> if (!flycam_active) { ...write block... } ----
# The exact text in the file (CRLF-preserved):
GOTO_BLOCK = (
    b'    static bool g_flycam_active = getenv("XG2_FLYCAM") != nullptr;\r\n'
    b'    if (g_flycam_active) goto flycam_skip;\r\n'
    b'    uint32_t camp = *(uint32_t*)(rdram + ((bike + 0x568u) & 0x1FFFFFFF));   // camera back-pointer\r\n'
    b'    if (camp >= 0x80000000u && camp < 0x80800000u) {\r\n'
)
IF_BLOCK = (
    b'    // XG2_FLYCAM: skip the per-bike view-object write so the host fly-cam can drive\r\n'
    b'    // the view independent of xg2_force_racer\'s parked-pose default. The fly-cam writes\r\n'
    b'    // the GLOBAL chase camera at 0x80090EA0 (see xg2_flycam PREPEND on func_80097F10).\r\n'
    b'    static bool g_flycam_active = getenv("XG2_FLYCAM") != nullptr;\r\n'
    b'    uint32_t camp = 0;\r\n'
    b'    if (!g_flycam_active) {\r\n'
    b'        camp = *(uint32_t*)(rdram + ((bike + 0x568u) & 0x1FFFFFFF));   // camera back-pointer\r\n'
    b'        if (camp >= 0x80000000u && camp < 0x80800000u) {\r\n'
)
if GOTO_BLOCK not in data:
    print('fix2a anchor missing'); sys.exit(2)
data = data.replace(GOTO_BLOCK, IF_BLOCK, 1)

# close the wrapping `if (!g_flycam_active)` block, drop the flycam_skip label, keep restart
LABEL_CLOSE = (
    b'    } else if (n < 4) {\r\n'
    b'        printf("[force-cam] bike+0x568 = %08X (not a camera ptr)\\n", camp);\r\n'
    b'    }\r\n'
    b'flycam_skip:;\r\n\r\n'
    b'    if (n++ < 4) { printf("[force-racer] render-time: forced racer0 transform + camera to start line\\n"); fflush(stdout); }\r\n'
    b'}'
)
LABEL_FIX = (
    b'        } else if (n < 4) {\r\n'
    b'            printf("[force-cam] bike+0x568 = %08X (not a camera ptr)\\n", camp);\r\n'
    b'        }\r\n'
    b'    }\r\n\r\n'
    b'    if (n++ < 4) { printf("[force-racer] render-time: forced racer0 transform + camera to start line\\n"); fflush(stdout); }\r\n'
    b'}'
)
if LABEL_CLOSE not in data:
    print('fix2b anchor missing'); sys.exit(2)
data = data.replace(LABEL_CLOSE, LABEL_FIX, 1)
print('[OK] fix2: goto+label converted to if (!g_flycam_active)')

open(PATH, 'wb').write(data)
print(f'wrote {PATH}; size={len(data)}')
