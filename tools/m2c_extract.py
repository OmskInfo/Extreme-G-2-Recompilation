import sys, re
# Extract a function by ADDRESS RANGE from a splat .text.s into m2c-friendly asm.
# Usage: m2c_extract.py <file.s> <name> <start_hex> <end_hex>
path, name, start, end = sys.argv[1], sys.argv[2], int(sys.argv[3],16), int(sys.argv[4],16)
out = ['glabel '+name]
pending = []                                 # labels seen since the last instruction line
alts = set()                                 # interior alt-entry label names (renamed to .L so m2c keeps one function)
for l in open(path, encoding='latin1'):
    al = re.match(r'\s*[ag]label\s+(\S+)', l)
    if al:
        if al.group(1) != name:
            pending.append(al.group(1)+':')
        continue
    lbl = re.match(r'\s*(\.L[0-9A-Fa-f]+):', l)
    if lbl:
        pending.append(lbl.group(1)+':'); continue
    m = re.search(r'/\*\s*[0-9A-Fa-f]+\s+([0-9A-Fa-f]{8})\s+[0-9A-Fa-f]{8}\s*\*/', l)
    if not m: continue
    addr = int(m.group(1),16)
    if start <= addr < end:
        instr = re.sub(r'/\*.*?\*/','',l).strip()
        if instr:
            for p in pending:
                out.append(p)
                if not p.startswith('.L'): alts.add(p[:-1])
            out.append('    '+instr)
    pending = []
txt = '\n'.join(out)
for a in alts:
    txt = re.sub(r'\b'+re.escape(a)+r'\b', '.Lalt_'+a, txt)
print(txt)
