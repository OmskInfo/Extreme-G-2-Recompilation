#!/usr/bin/env python3
# Jump-table-aware m2c decompile for the XG2 splat disasm.
# Usage: m2c_decomp.py <func_name>
# - Locates the function by its alabel/glabel (start addr) and the next label (end addr).
# - Finds jtbl_XXXX references inside it, pulls the table words from extracted/full_code.bin,
#   injects .L<addr>: labels at any jtbl target that the disasm didn't already label,
#   emits the jump tables in a .rodata section, and runs m2c.
import sys, re, struct, subprocess, os

S = 'disasm_full/full_code_8004BA20.text.s'
BIN = 'extracted/full_code.bin'
BASE = 0x8004BA20
PY = sys.executable
CODE_LO, CODE_HI = 0x8004BA20, 0x8016C1C4

fn = sys.argv[1]
lines = open(S, encoding='latin1').read().splitlines()
img = open(BIN, 'rb').read()

def word(vram):
    off = vram - BASE
    return struct.unpack('>I', img[off:off+4])[0]

# find function start line + start addr
def addr_at(i):
    for j in range(i, min(i+3, len(lines))):
        m = re.search(r'/\*\s*[0-9A-Fa-f]+\s+([0-9A-Fa-f]{8})\s+', lines[j])
        if m: return int(m.group(1), 16)
    return None

start_line = start = end = None
for i, l in enumerate(lines):
    if re.match(r'\s*[ag]label\s+' + re.escape(fn) + r'\b', l):
        start_line = i; start = addr_at(i)
        for k in range(i+1, len(lines)):
            if re.match(r'\s*[ag]label\b', lines[k]):
                end = addr_at(k); break
        break
if start is None:
    sys.exit(f"{fn} not found")

# collect jtbl bases referenced in the function
jtbls = []
for l in lines[start_line:]:
    a = addr_at2 = None
    m = re.search(r'jtbl_([0-9A-Fa-f]{8})', l)
    if m:
        b = int(m.group(1), 16)
        if b not in jtbls: jtbls.append(b)
    if re.match(r'\s*[ag]label\b', l) and not re.search(re.escape(fn), l) and l is not lines[start_line]:
        pass
    ad = addr_at2
# stop scanning jtbls at function end (re-scan just the function body range)
jtbls = []
i = start_line
while i < len(lines):
    if i != start_line and re.match(r'\s*[ag]label\b', lines[i]): break
    m = re.search(r'jtbl_([0-9A-Fa-f]{8})', lines[i])
    if m:
        b = int(m.group(1), 16)
        if b not in jtbls: jtbls.append(b)
    i += 1

jtbls.sort()
# read each table's words: stop at next table base, or when a word leaves the code range
tables = {}
targets = set()
for idx, b in enumerate(jtbls):
    limit = jtbls[idx+1] if idx+1 < len(jtbls) else b + 0x400
    ws = []
    a = b
    while a < limit:
        w = word(a)
        if not (CODE_LO <= w < CODE_HI): break
        ws.append(w); targets.add(w); a += 4
    tables[b] = ws

# build the function body with injected labels at jtbl targets
out = ['glabel ' + fn]
labeled = set()
# first pass: which target addrs already have a .L label line
existing = set()
i = start_line + 1
while i < len(lines):
    if re.match(r'\s*[ag]label\b', lines[i]): break
    lm = re.match(r'\s*\.L([0-9A-Fa-f]{8}):', lines[i])
    if lm: existing.add(int(lm.group(1), 16))
    i += 1

i = start_line + 1
while i < len(lines):
    if re.match(r'\s*[ag]label\b', lines[i]): break
    l = lines[i]
    lm = re.match(r'\s*(\.L[0-9A-Fa-f]+):', l)
    if lm:
        out.append(lm.group(1) + ':'); i += 1; continue
    m = re.search(r'/\*\s*[0-9A-Fa-f]+\s+([0-9A-Fa-f]{8})\s+[0-9A-Fa-f]{8}\s*\*/', l)
    if not m: i += 1; continue
    ad = int(m.group(1), 16)
    if ad in targets and ad not in existing:
        out.append(f'.L{ad:08X}:')
    instr = re.sub(r'/\*.*?\*/', '', l).strip()
    if instr: out.append('    ' + instr)
    i += 1

# emit jump tables as rodata
out.append('')
out.append('.section .rodata')
for b, ws in tables.items():
    out.append(f'glabel jtbl_{b:08X}')
    for w in ws:
        out.append(f'.word .L{w:08X}')
    out.append('')

asm = '\n'.join(out)
tmp = os.path.join(os.environ.get('TEMP', '.'), f'_m2c_{fn}.s')
open(tmp, 'w').write(asm)
r = subprocess.run([PY, 'm2c/m2c.py', tmp], capture_output=True, text=True)
print(r.stdout)
if r.returncode != 0 or 'failure' in r.stdout.lower():
    sys.stderr.write(r.stderr)
