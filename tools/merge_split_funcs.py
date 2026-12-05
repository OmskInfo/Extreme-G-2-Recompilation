#!/usr/bin/env python3
# Regenerates the game functions that N64Recomp split in two at false symbols, and writes them to
# RecompOutput/merged_funcs.c, which tools/patch_libultra.py splices over the split bodies.
#
# The symbol list behind boot_code.c has function labels that came from data words disassembled as
# bltzal/bgezal (for example func_800975AC). Each one cuts a real function short: branches past the
# cut land on a label at the top of the wrong function, a jr $ra delay slot can end up in the next
# function, and code after the cut is only reachable by falling off the end. This script rebuilds
# the code image from disasm_full, takes the function table from RecompOutput/recomp_overlays.inl
# plus boot_code.toml's ignored list, drops the false labels in SPLITS, and recompiles the parents
# over their full extent.
#
# usage: python3 -I tools/merge_split_funcs.py <path to N64Recomp>
import os
import re
import struct
import subprocess
import sys
import tempfile

BASE = 0x8004BA20

# False labels inside real code (found by checking which labels have no jal/j caller and do not
# follow a jr $ra). Labels inside data regions are left alone: nothing executes them.
SPLITS = [
    0x800975AC, 0x800ACBC8, 0x800BE064, 0x800EB94C, 0x800EC15C, 0x800ECA84, 0x800ECC0C,
    0x800ECCDC, 0x800ECD8C, 0x800EDC1C, 0x800EDCEC, 0x800EE1BC, 0x800EEA34, 0x800EEDC4,
    0x800EFC54, 0x800EFDDC, 0x800F02B4, 0x800F0324, 0x800F04B4, 0x800F141C, 0x800F1584,
    0x800F1BFC, 0x800F230C, 0x800F244C, 0x800F262C, 0x800F263C, 0x800F2DFC,
]

# Functions missing from boot_code.c: ones reached only through a pointer (0x800EABCC, 0x800EB768,
# 0x80111208; 0x800EABCC sat after the one-instruction callback 0x800EABC4, which swallowed it), and
# ones that were on the ignored list (0x800974CC draws pickups and shots, 0x800DFEFC opens name entry,
# 0x800AC56C, 0x800EFCC8 and 0x800F2C30 were ignored only because of their false splits).
EXTRA = {0x800974CC: 0x3F0, 0x800AC56C: 0xBCC, 0x800DFEFC: 0x80, 0x800EABC4: 0x8, 0x800EABCC: 0x418,
         0x800EB768: 0x1080, 0x800EFCC8: 0x180, 0x800F2C30: 0x420, 0x80111208: 0x2A4}


def main():
    if len(sys.argv) != 2:
        print(__doc__ or 'usage: merge_split_funcs.py <N64Recomp>')
        return 1

    recomp = os.path.abspath(sys.argv[1])
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

    inl = open(os.path.join(root, 'RecompOutput/recomp_overlays.inl')).read()
    table = {BASE + int(o, 16): int(s, 16) for o, s in
             re.findall(r'\.offset = 0x([0-9A-Fa-f]+), \.rom_size = 0x([0-9A-Fa-f]+)', inl)}
    toml = open(os.path.join(root, 'boot_code.toml')).read()
    ignored = [int(x, 16) for x in re.findall(r'"func_([0-9A-F]{8})"', toml) if int(x, 16) not in EXTRA]

    end = max(a + s for a, s in table.items())
    img = bytearray(end - BASE)
    insn = re.compile(r'\s*/\* [0-9A-F]+ ([0-9A-F]{8}) ([0-9A-F]{8}) \*/')

    for line in open(os.path.join(root, 'disasm_full/full_code_8004BA20.text.s')):
        m = insn.match(line)

        if m:
            off = int(m.group(1), 16) - BASE

            if 0 <= off and off + 4 <= len(img):
                img[off:off + 4] = struct.pack('>I', int(m.group(2), 16))

    starts = sorted((set(table) | set(ignored) | set(EXTRA)) - set(SPLITS))
    starts.append(end)
    sizes = {a: starts[i + 1] - a for i, a in enumerate(starts[:-1])}

    # Keep the table's own sizes except where a false label was removed or a function was added.
    parents = set(EXTRA)

    for s in SPLITS:
        parent = max(a for a in starts if a < s)

        # Ignored functions stay empty stubs (src/game/xg2_stubs.c).
        if parent not in ignored:
            parents.add(parent)

    for a in list(sizes):
        if a in table and a not in parents:
            sizes[a] = table[a]

    sizes.update(EXTRA)

    work = tempfile.mkdtemp(prefix='xg2merge_')
    open(os.path.join(work, 'code.bin'), 'wb').write(img)
    lines = ['[[section]]', 'name = ".text"', 'rom = 0x0', 'vram = 0x%X' % BASE,
             'size = 0x%X' % len(img), 'functions = [']

    for a in sorted(sizes):
        lines.append('    { name = "func_%08X", vram = 0x%08X, size = 0x%X },' % (a, a, sizes[a]))

    lines.append(']')
    open(os.path.join(work, 'syms.toml'), 'w').write('\n'.join(lines) + '\n')
    open(os.path.join(work, 'cfg.toml'), 'w').write(
        '[input]\nsymbols_file_path = "syms.toml"\nrom_file_path = "code.bin"\noutput_func_path = "out"\n'
        '[patches]\nignored = [%s]\n' % ', '.join('"func_%08X"' % a for a in ignored if a not in SPLITS))
    os.makedirs(os.path.join(work, 'out'))
    subprocess.run([recomp, 'cfg.toml'], cwd=work, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

    out_dir = os.path.join(work, 'out')
    gen = ''.join(open(os.path.join(out_dir, f)).read() for f in sorted(os.listdir(out_dir)) if f.endswith('.c'))
    gen = gen.replace('#include', 'RECOMP_FUNC #include')
    bodies = []

    for a in sorted(parents):
        name = 'func_%08X' % a
        i = gen.find('RECOMP_FUNC void %s(' % name)

        if i < 0:
            print('N64Recomp did not produce %s' % name)
            return 1

        j = gen.find('RECOMP_FUNC', i + 10)
        body = gen[i:j if j > 0 else None].rstrip() + '\n'

        if not body.endswith(';}\n'):
            print('N64Recomp output for %s is incomplete' % name)
            return 1

        bodies.append(body)
        print('%s: 0x%X bytes' % (name, sizes[a]))

    header = ('// Generated by tools/merge_split_funcs.py: functions N64Recomp split at false symbols,\n'
              '// recompiled over their full extent. tools/patch_libultra.py splices these into boot_code.c.\n\n')
    open(os.path.join(root, 'RecompOutput/merged_funcs.c'), 'w').write(header + '\n'.join(bodies))
    return 0


if __name__ == '__main__':
    sys.exit(main())
