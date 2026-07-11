"""Full XG2 ROM extractor.

Container format (reverse-engineered 2026-06-14):
- Segment table @ rom 0x124C: tag "2fak", then (rom_offset, size) u32 pairs.
- Boot block @ 0x1620: 24-byte header [1][0][0x18]["LZSS"][dsize][csize] + stream.
- Archive cluster: header [count][?][data_rel] then `count` 16-byte descriptors
  [tag][dsize][csize][end_off]. tag is "LZSS" or "LHUF". File data lives at
  cluster+data_rel onward, consecutive in descriptor order, each occupying an
  8-byte-aligned slot; end_off[i] = running offset to end of file i.
Codecs: LZSS (tools/lzss.py, cracked) and LHUF (LZ+Huffman, NOT YET cracked).
"""
import struct, os, sys
sys.path.insert(0, os.path.dirname(__file__))
from lzss import decompress, MAGIC as LZSS
import lhuf

LHUF = 0x4C485546  # "LHUF"
COPY = 0x434F5059  # "COPY" (stored uncompressed)
TAGS = (LZSS, LHUF, COPY)
ROM = r"C:\Users\pi\game\xg2.z64"
OUT = r"C:\Users\pi\game\extracted"
SEGTABLE = 0x124C


def extract_cluster(data, base, tag_name):
    count, _w1, data_rel = struct.unpack_from(">3I", data, base)
    if count == 0 or count > 100000:
        return None
    t0 = struct.unpack_from(">I", data, base + 12)[0]
    if t0 not in TAGS:
        return None
    stats = {"LZSS": 0, "LHUF": 0, "COPY": 0, "bytes": 0, "fail": 0}
    prev_end = data_rel
    for i in range(count):
        tag, dsize, csize, end_off = struct.unpack_from(">4I", data, base + 12 + i * 16)
        if tag not in TAGS:
            break
        doff = base + prev_end
        if tag == LZSS:
            out = decompress(data[doff:doff + csize + 8], dsize)
            ok = len(out) == dsize
        elif tag == COPY:
            out = data[doff:doff + dsize]
            ok = len(out) == dsize
        else:  # LHUF
            out = lhuf.decompress(data[doff:doff + csize + 16], dsize, fill=0x00)
            ok = len(out) == dsize
        if ok:
            with open(os.path.join(OUT, f"{tag_name}_{i:04d}.bin"), "wb") as f:
                f.write(out)
            key = {LZSS: "LZSS", COPY: "COPY", LHUF: "LHUF"}[tag]
            stats[key] += 1
            stats["bytes"] += dsize
        else:
            stats["fail"] += 1
        prev_end = end_off
    return stats


def main():
    os.makedirs(OUT, exist_ok=True)
    data = open(ROM, "rb").read()

    ver, _z, hsize, magic, dsize, csize = struct.unpack_from(">6I", data, 0x1620)
    if magic == LZSS:
        out = decompress(data[0x1620 + hsize:0x1620 + hsize + csize], dsize)
        open(os.path.join(OUT, "boot_code.bin"), "wb").write(out)
        print(f"boot_code.bin: {len(out):#x} bytes\n")

    seg = SEGTABLE + 4
    segs = []
    while seg + 8 <= len(data):
        off, size = struct.unpack_from(">2I", data, seg)
        if 0x1000 <= off < len(data) and 0 < size <= len(data):
            segs.append((off, size))
            seg += 8
        elif off == 0 and size == 0 and len(segs) <= 4:
            seg += 8
        else:
            break

    tot_lzss = tot_lhuf = tot_bytes = 0
    for idx, (off, size) in enumerate(segs):
        st = extract_cluster(data, off, f"seg{idx:02d}")
        if st:
            print(f"seg{idx:02d} @ {off:#08x} sz {size:#8x}: "
                  f"LZSS={st['LZSS']} LHUF={st['LHUF']} COPY={st['COPY']} fail={st['fail']} "
                  f"-> {st['bytes']:#x} bytes")
            tot_lzss += st["LZSS"]; tot_lhuf += st["LHUF"]; tot_bytes += st["bytes"]
        else:
            head = struct.unpack_from(">I", data, off)[0]
            print(f"seg{idx:02d} @ {off:#08x} sz {size:#8x}: not a cluster (head={head:#x})")

    print(f"\nExtracted {tot_lzss} LZSS + {tot_lhuf} LHUF files from clusters "
          f"({tot_bytes/1024/1024:.2f} MB decompressed).")


if __name__ == "__main__":
    main()
