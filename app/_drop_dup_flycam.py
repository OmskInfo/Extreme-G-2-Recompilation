#!/usr/bin/env python3
"""Drop the orphan duplicate of xg2_flycam that ended up inside main().

The previous fix-script COPIED the chunk before int main() without REMOVING the original
inside main(); we now have two `extern "C" void xg2_flycam` definitions, only the first
(before main) is wanted. Remove everything from the SECOND banner-comment line up to and
including the function's closing `}`.

Strategy: find FIRST `extern "C" void xg2_flycam` -> let its position + body length be the
canonical chunk. Then DELETE the equivalent range starting at SECOND `extern "C" void xg2_flycam`
- banner-back to its banner-start.
"""
import sys
PATH = r'app\main.cpp'
data = open(PATH, 'rb').read()

# locate both definitions
idx = 0
positions = []
while True:
    j = data.find(b'extern "C" void xg2_flycam', idx)
    if j < 0: break
    positions.append(j)
    idx = j + 1
if len(positions) != 2:
    print(f'expected 2 defs, found {len(positions)}:', positions); sys.exit(2)
P0, P1 = positions[0], positions[1]                       # P0 = before main() (correct), P1 = orphan

# the canonical chunk in the file:
# - banner starts at the `// ===` comment RIGHT before P0
# - ends at the closing `}` of the function -- the line `}` (surrounded by CRLFs)
# detect by finding "    }\n" or "\r\n}\r\n" right after where `cam[0x1DC / 4] = 0.0f;` appears
# p0_banner_start: walk back through `\r\n` runs to find `\r\n// ==` marker
p0_banner = data.rfind(b'// ============================================================================\r\n// XG2_FLYCAM', 0, P0)
# include the blank CRLFs that immediately precede the banner so the deletion is tidy
# we'll trim leading CRLFs at insertion boundary
pre_banner = p0_banner
while pre_banner > 0 and data[pre_banner:pre_banner+2] == b'\r\n':
    pre_banner -= 0   # placeholder; we'll just keep one blank CRLF in front

# p0_close: scan forward from P0 to find the matching `}` of the function. The function has
# exactly the pattern `cam[0x1DC / 4] = 0.0f;\r\n}` -- find that.
CLOSE_MARK = b'cam[0x1DC / 4] = 0.0f;\r\n}\r\n'
i = P0
j = data.find(CLOSE_MARK, i)
if j < 0:
    print('cannot find close pattern after first def'); sys.exit(2)
# close of function ends at the `}\r\n` -> mark end AFTER the second `\r\n`
p0_close_end = j + len(CLOSE_MARK)
length = p0_close_end - p0_banner          # length of chunk (banner + def + body + closing)

# slice the orphan: from its banner-precursor in the SECOND copy to banner+length back.
# We need to find the second banner's start separately. Use the bytes between P0 and P1 to
# count how far back the banner is. Since the chunk is identical text, offset from P0 to its
# banner equals offset from P1 to second banner's banner.
banner_offset_in_chunk = p0_banner - data.rfind(b'// ============================================================================\r\n// XG2_FLYCAM', 0, P0)   # should be 0
# Simpler: search for the second banner-mark near P1.
second_banner_starts = []
scan = 0
while True:
    k = data.find(b'// ============================================================================\r\n// XG2_FLYCAM', scan)
    if k < 0: break
    second_banner_starts.append(k); scan = k + 1
if len(second_banner_starts) != 2:
    print(f'banner count != 2: {second_banner_starts}'); sys.exit(2)
B1 = second_banner_starts[1]               # second banner start (orphan's banner)
# trim back any blank CRLFs that immediately precede B1 (tidy deletion)
B1_start = B1
while B1_start > 0 and data[B1_start-2:B1_start] == b'\r\n':
    B1_start -= 2
# orphan ends at B1_start + length (preserve the second copy = first copy length)
E1 = B1_start + length
# safety: don't cross the EOF
E1 = min(E1, len(data))

# delete orphan range, replace with a single CRLF for tidy re-join
data = data[:B1_start] + b'\r\n' + data[E1:]

# confirm we now have exactly ONE xg2_flycam def
positions2 = []
idx = 0
while True:
    j = data.find(b'extern "C" void xg2_flycam', idx)
    if j < 0: break
    positions2.append(j); idx = j + 1

# also confirm exactly ONE banner
banner2 = []
scan = 0
while True:
    k = data.find(b'// ============================================================================\r\n// XG2_FLYCAM', scan)
    if k < 0: break
    banner2.append(k); scan = k + 1

# also confirm xg2_flycam is BEFORE int main (file order)
INTM = data.find(b'int main(int, char**) {')
assert INTM > 0
loc_ok = positions2[0] < INTM

print(f'[OK] orphan deleted; {len(positions2)} xg2_flycam def, {len(banner2)} banner; '
      f'def@byte={positions2[0]}, main@byte={INTM}, before_main={loc_ok}')
open(PATH, 'wb').write(data)
print(f'wrote {PATH}; size={len(data)}')
