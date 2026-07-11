import sys,re
# m2c_jtbl.py <file.s> <func> <start_hex> <end_hex> <jtbl1> [jtbl2 ...]
# Extracts a function AND its jump tables, injecting .L labels at jtbl targets,
# emitting tables as rodata so m2c can resolve the switch.
S=sys.argv[1]; FN=sys.argv[2]
FN_START=int(sys.argv[3],16); FN_END=int(sys.argv[4],16)
jtbl_names=sys.argv[5:]
lines=open(S,encoding='latin1').read().splitlines()

def jtbl_targets(name):
    out=[]
    for i,l in enumerate(lines):
        if l.strip().startswith(name+':'):
            for l2 in lines[i+1:]:
                if re.match(r'\s*(jtbl_|alabel|glabel)',l2): break
                m=re.search(r'/\*\s*[0-9A-Fa-f]+\s+[0-9A-Fa-f]{8}\s+([0-9A-Fa-f]{8})\s*\*/',l2)
                if m: out.append(m.group(1).upper())
            break
    return out

tables={n:jtbl_targets(n) for n in jtbl_names}
targets=set()
for v in tables.values(): targets|=set(v)

print('.section .text')
print('glabel '+FN)
for l in lines:
    if re.match(r'\s*[ag]label\b',l): continue
    lbl=re.match(r'\s*(\.L[0-9A-Fa-f]+):',l)
    if lbl: print(lbl.group(1)+':'); continue
    m=re.search(r'/\*\s*[0-9A-Fa-f]+\s+([0-9A-Fa-f]{8})\s+[0-9A-Fa-f]{8}\s*\*/',l)
    if not m: continue
    addr=int(m.group(1),16)
    if FN_START<=addr<FN_END:
        a=m.group(1).upper()
        if a in targets: print(f'.L{a}:')
        instr=re.sub(r'/\*.*?\*/','',l).strip()
        if instr: print('    '+instr)
print('.section .rodata')
for n,tgts in tables.items():
    print('glabel '+n)
    for t in tgts: print(f'.word .L{t}')
