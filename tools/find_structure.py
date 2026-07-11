"""Map the raw-loader vs compressed-payload structure of the XG2 ROM.
1) Locate every 'jr $ra' (extent of raw code).
2) Scan for known N64 compression magics (MIO0/Yay0/Yaz0/gzip).
3) Sample bytes right after the loader to eyeball the payload format.
"""
ROM = r"C:\Users\pi\game\xg2.z64"
JR_RA = 0x03E00008

with open(ROM, "rb") as f:
    data = f.read()
end = len(data)

print("=== jr $ra locations (raw code extent) ===")
for i in range(0, end - 3, 4):
    if int.from_bytes(data[i:i+4], "big") == JR_RA:
        print(f"  rom {i:#08x}")

print("\n=== Known compression / container magics ===")
magics = {
    b"MIO0": "MIO0", b"Yay0": "Yay0", b"Yaz0": "Yaz0",
    b"\x1f\x8b": "gzip", b"GZIP": "GZIP", b"LZ77": "LZ77",
    b"FORM": "IFF/FORM", b"\x11\x00": "?", b"ZLB\x00": "ZLB",
}
found = {}
for m, name in magics.items():
    idx = data.find(m)
    count = 0
    positions = []
    start = 0
    while True:
        p = data.find(m, start)
        if p < 0:
            break
        count += 1
        if len(positions) < 6:
            positions.append(p)
        start = p + 1
        if count > 100000:
            break
    if count:
        print(f"  {name:>8} ({m!r}): {count} hits, first @ {['%#x'%x for x in positions]}")

print("\n=== First 32 bytes at a few offsets (eyeball payload) ===")
for off in (0x1000, 0x2000, 0x10000, 0x20000, 0x40000):
    chunk = data[off:off+32]
    hexs = " ".join(f"{b:02X}" for b in chunk)
    asc = "".join(chr(b) if 32 <= b < 127 else "." for b in chunk)
    print(f"  {off:#08x}: {hexs}")
    print(f"             |{asc}|")
