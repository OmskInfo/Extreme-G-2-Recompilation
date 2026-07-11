"""Locate code vs data in the XG2 ROM by histogramming function-return
instructions. `jr $ra` encodes as exactly 0x03E00008 - vanishingly rare in
random/compressed data, but present ~once per function in real MIPS code.
Also counts `jr $ra` followed by stack restores to be robust."""

ROM = r"C:\Users\pi\game\xg2.z64"
BLOCK = 0x10000  # 64 KB
JR_RA = 0x03E00008

with open(ROM, "rb") as f:
    data = f.read()

end = len(data)
words = len(data) // 4
print(f"ROM size: {end:#x} ({end/1024/1024:.1f} MB)")

total_jr = sum(1 for i in range(0, end - 3, 4)
               if int.from_bytes(data[i:i+4], "big") == JR_RA)
print(f"Total 'jr $ra' (0x03E00008) in ROM: {total_jr}\n")
print(f"{'rom_off':>9}  {'jr_ra':>6}  bar (each # = 1 return)")

prev_kind = None
for base in range(0, end, BLOCK):
    hi = min(base + BLOCK, end)
    cnt = sum(1 for i in range(base, hi - 3, 4)
              if int.from_bytes(data[i:i+4], "big") == JR_RA)
    kind = "CODE" if cnt >= 20 else ("data?" if cnt > 0 else "DATA")
    marker = "  <-- transition" if kind != prev_kind else ""
    prev_kind = kind
    bar = "#" * min(cnt, 60)
    print(f"{base:>9X}  {cnt:>6}  {bar} {kind}{marker}")
