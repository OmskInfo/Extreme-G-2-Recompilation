import re, sys
# Audit RecompOutput/boot_code.c.orig for RECOMP functions whose body can fall off the end
# (the code at the end is REACHABLE and not a return/goto). On real MIPS these fall through into
# the next function label; N64Recomp emits a silent early return instead -> dropped code.
# Found via the bike-ambient bug (func_800F1B64 -> func_800F1BFC).
#
# Reachability rule for the function tail: walking backward from the last statement,
#  - hit return/goto BEFORE any label -> tail is dead delay-slot duplication -> benign
#  - hit a label (L_xxx:) first -> something jumps there -> tail is REACHABLE -> real fall-through
#  - hit neither (straight line from entry) -> no return at all -> real fall-through
#    (unless the body is empty -- overlay stubs with only the prologue)
path = sys.argv[1] if len(sys.argv) > 1 else 'RecompOutput/boot_code.c.orig'
txt = open(path, encoding='latin1').read()

funcs = re.findall(r'RECOMP_FUNC void (func_\w+)\(uint8_t\* rdram, recomp_context\* ctx\) \{(.*?)\n;\}',
                   txt, re.S)
print(f"{len(funcs)} functions scanned")
flagged = []
for name, body in funcs:
    lines = [l.strip() for l in body.split('\n')]
    stmts = [l for l in lines if l and not l.startswith('//')]
    # drop the standard prologue vars
    while stmts and re.match(r'(uint64_t hi|int c1cs)', stmts[0]):
        stmts.pop(0)
    if not stmts:
        continue  # empty stub (overlay placeholder)
    last = stmts[-1]
    if last.startswith('return') or last.startswith('goto'):
        continue
    verdict = 'no-return-at-all'
    for l in reversed(stmts[:-1]):
        if re.match(r'return\b|goto\b', l):
            verdict = 'dead-tail'
            break
        if re.match(r'L_[0-9A-Fa-f]+:', l):
            verdict = 'REACHABLE-fallthrough'
            break
    if verdict != 'dead-tail':
        flagged.append((name, verdict, last))
for name, verdict, last in flagged:
    print(f"{name}: {verdict}: ...{last[:80]}")
print(f"{len(flagged)} real fall-off-the-end functions")
