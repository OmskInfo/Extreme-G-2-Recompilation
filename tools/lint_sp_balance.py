#!/usr/bin/env python3
# Lint the carved function set (same boundaries as build_elf.py) for stack-frame balance:
# a function whose carved range STARTS with a prologue (addiu sp,sp,-X) but contains NO matching
# restore (addiu sp,sp,+X) will, when recompiled, allocate stack and never free it. Called per-frame,
# that leaks the caller's sp (the id4 register-corruption signature: recv reads queue ptr from a
# stack slot at the wrong sp -> NULL -> "thread register corruption"). Fix = extend the function
# through its real epilogue via EXCLUDE_BOUNDARIES merges (tools/merge_unstub.py).
#
# NOTE: thread entry bodies (infinite loops, never return) and stubbed/ignored functions are expected
# hits; only REAL, returning functions flagged here are actual leakers.
import re, struct, csv, bisect, sys

code = open('extracted/full_code.bin', 'rb').read()
VRAM = 0x8004BA20; END = VRAM + len(code)
def word(v):
    o = v - VRAM
    return struct.unpack('>I', code[o:o+4])[0]

# --- replicate build_elf.py's boundary computation (keep in sync!) ---
import importlib.util
spec = importlib.util.spec_from_file_location('be', 'tools/build_elf.py')
# build_elf runs at import; instead re-parse its EXTRA/EXCLUDE/NO_TRIM literals
src = open('tools/build_elf.py', encoding='latin1').read()
EXCL = set(int(x, 16) for x in re.findall(r'0x[0-9A-Fa-f]+', re.search(r'EXCLUDE_BOUNDARIES = \{(.*?)\}', src, re.S).group(1)))
NO_TRIM = set(int(x, 16) for x in re.findall(r'0x[0-9A-Fa-f]+', re.search(r'NO_TRIM = \{(.*?)\}', src, re.S).group(1)))
EXTRA = [0x8004E0F8, 0x800541C0, 0x800602A0, 0x80070B0C, 0x80086F60, 0x8008DE28, 0x800BE068, 0x8004E21C, 0x8004E1B8]
for l in open('missing_funcs.txt'):
    l = l.strip()
    if l.startswith('0x'): EXTRA.append(int(l, 16))

addrs = []; data = []
DT = {"f32", "f64", "@jumptable", "u8", "s16", "u16", "s8", "u32", "s32", ""}
for row in csv.DictReader(open('disasm_full/context.csv', newline='')):
    a = int(row['address'], 16); t = row.get('getType')
    if not (VRAM <= a < END): continue
    if t == "@function": addrs.append(a)
    elif t in DT and not row['getName'].startswith('.L'): data.append(a)
addrs.extend(a for a in EXTRA if VRAM <= a < END)
addrs = sorted(set(a for a in addrs if a not in EXCL))
ds = sorted(set(d for d in data if d not in set(EXTRA)))

ignored = set(re.findall(r'"(func_[0-9A-Fa-f]+)"',
              re.search(r'ignored\s*=\s*\[(.*?)\]', open('boot_code.toml', encoding='latin1').read(), re.S).group(1)))

bad = []
for i, a in enumerate(addrs):
    nxt = addrs[i+1] if i+1 < len(addrs) else END
    di = bisect.bisect_right(ds, a)
    if di < len(ds) and ds[di] < nxt: nxt = ds[di]
    o = a - VRAM; e = nxt - VRAM
    body = code[o:e]
    last = body.rfind(b'\x03\xe0\x00\x08')
    if a in NO_TRIM: size = e - o
    elif last >= 0: size = min(last + 8, e - o)
    else: size = e - o
    s = a; en = a + size
    w0 = word(s)
    frame = (0x10000 - (w0 & 0xFFFF)) if ((w0 >> 16) == 0x27BD and (w0 & 0x8000)) else 0
    if not frame: continue
    v = s + 4; ok = False
    while v < en:
        w = word(v)
        if (w >> 16) == 0x27BD and (w & 0xFFFF) == frame: ok = True; break
        v += 4
    if not ok: bad.append((a, en, frame))

print("prologue-without-restore (potential sp leakers):")
for a, en, fr in bad:
    nm = f"func_{a:08X}"
    tag = " [IGNORED/stub]" if nm in ignored else (" [thread-entry?]" if a in EXTRA else "  <== REAL, check!")
    print(f"  {nm} [{a:08X}..{en:08X}] frame=0x{fr:X}{tag}")
