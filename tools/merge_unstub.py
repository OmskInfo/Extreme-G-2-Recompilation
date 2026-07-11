#!/usr/bin/env python3
# Un-stub a mis-split function by merging its absorbed sub-boundaries.
# Usage: merge_unstub.py <parent_func> <boundary1> <boundary2> ...
#   - adds each boundary addr to EXCLUDE_BOUNDARIES in tools/build_elf.py
#   - removes <parent_func> and any absorbed boundary funcs from boot_code.toml ignore list
#   - comments out the stubs (in runtest/stubs.c) for the parent and any absorbed boundary funcs
import sys, re

parent = sys.argv[1]
bounds = [int(x, 16) for x in sys.argv[2:]]
bound_names = ["func_%08X" % b for b in bounds]

# 1) EXCLUDE_BOUNDARIES in build_elf.py
be = open('tools/build_elf.py', encoding='latin1').read()
m = re.search(r'EXCLUDE_BOUNDARIES = \{(.*?)\}', be, re.S)
existing = set(int(x, 16) for x in re.findall(r'0x[0-9A-Fa-f]+', m.group(1)))
add = [b for b in bounds if b not in existing]
if add:
    extra = "".join(",\n                      0x%08X" % b for b in add)
    be = be[:m.end()-1] + extra + be[m.end()-1:]
    open('tools/build_elf.py', 'w', encoding='latin1').write(be)
print("EXCLUDE_BOUNDARIES += ", [hex(b) for b in add])

# 2) ignore list: remove parent + any absorbed boundary funcs
t = open('boot_code.toml', encoding='latin1').read()
mm = re.search(r'(ignored\s*=\s*\[)(.*?)(\])', t, re.S)
funcs = re.findall(r'"(func_[0-9A-Fa-f]+)"', mm.group(2))
remove = set([parent] + bound_names)
kept = [f for f in funcs if f not in remove]
removed = [f for f in funcs if f in remove]
open('boot_code.toml', 'w', encoding='latin1').write(
    t[:mm.start()] + mm.group(1) + " " + ", ".join('"%s"' % x for x in kept) + " " + mm.group(3) + t[mm.end():])
print("un-ignored:", removed)

# 3) comment stubs for parent + absorbed boundary funcs
s = open('runtest/stubs.c', encoding='latin1').read().splitlines()
targets = set([parent] + bound_names)
out = []; rm = 0
for l in s:
    if any(re.search(r'\bvoid\s+%s\s*\(' % f, l) for f in targets) and not l.strip().startswith('//'):
        out.append('// [merged/un-ignored] ' + l); rm += 1
    else:
        out.append(l)
open('runtest/stubs.c', 'w', encoding='latin1').write('\n'.join(out) + '\n')
print("stubs commented:", rm)
