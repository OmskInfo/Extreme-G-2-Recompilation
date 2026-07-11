"""Scan the XG2 ROM measuring MIPS instruction validity density to locate
the code -> data boundary of the first (boot/main) code segment.

Reads big-endian words from the z64 ROM starting at the code start offset and,
in fixed-size windows, counts how many words decode as valid/implemented MIPS
instructions. Code regions score near 100%; data/asset regions score low.
"""
import sys
import rabbitizer

ROM = r"C:\Users\pi\game\xg2.z64"
CODE_START = 0x1090          # ROM offset where game code begins
VRAM_START = 0x8004B490      # vram corresponding to CODE_START
WINDOW = 0x100               # 256 bytes = 64 instructions per window

with open(ROM, "rb") as f:
    data = f.read()

end = len(data)
BLOCK = 0x10000  # 64 KB macro blocks
print(f"ROM size: {end:#x} ({end/1024/1024:.1f} MB)")
print(f"Macro layout in {BLOCK//1024}KB blocks (valid MIPS density + zero-fill ratio)\n")
print(f"{'rom_off':>9}  {'valid%':>7} {'zero%':>6}  bar")


def density(lo, hi):
    valid = total = zero = 0
    for off in range(lo, hi, 4):
        word = int.from_bytes(data[off:off + 4], "big")
        total += 1
        if word == 0:
            zero += 1
        instr = rabbitizer.Instruction(word, off)
        if instr.isImplemented() and instr.isValid():
            valid += 1
    return (100 * valid / total if total else 0,
            100 * zero / total if total else 0)


prev_kind = None
for base in range(0, end, BLOCK):
    pct, zpct = density(base, min(base + BLOCK, end))
    bar = "#" * int(pct / 5)
    # crude classification
    if pct >= 60:
        kind = "CODE"
    elif zpct > 60:
        kind = "ZERO"
    else:
        kind = "DATA"
    marker = "  <-- transition" if kind != prev_kind else ""
    prev_kind = kind
    print(f"{base:>9X}  {pct:>6.0f}% {zpct:>5.0f}%  {bar:<20} {kind}{marker}")
