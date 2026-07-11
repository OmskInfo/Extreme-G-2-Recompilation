"""XG2 LZSS decompressor, reverse-engineered from the loader at rom 0x1098.

Block header (24 bytes, big-endian words):
  [0] version (1)
  [1] 0
  [2] header size (0x18)
  [3] magic "LZSS" (0x4C5A5353)
  [4] decompressed size
  [5] compressed size
  ...then compressed stream.

Stream: flag byte (LSB first); flag bit 1 => literal byte; flag bit 0 =>
2-byte match: offset = b1 | ((b2 & 0xF0) << 4); length = (b2 & 0x0F) + 3.
4096-byte ring buffer, zero-init, start position 0xFEE.
"""
import struct

RING = 4096
START = 0xFEE
MAGIC = 0x4C5A5353


def decompress(comp, out_size):
    ring = bytearray(RING)
    r = START
    out = bytearray()
    src = 0
    flags = 0
    nbits = 0
    n = len(comp)
    while len(out) < out_size and src < n:
        if nbits == 0:
            flags = comp[src]; src += 1
            nbits = 8
        bit = flags & 1
        flags >>= 1
        nbits -= 1
        if bit:  # literal
            if src >= n:
                break
            b = comp[src]; src += 1
            out.append(b)
            ring[r] = b; r = (r + 1) & (RING - 1)
        else:    # match
            if src + 1 >= n:
                break
            b1 = comp[src]; b2 = comp[src + 1]; src += 2
            offset = b1 | ((b2 & 0xF0) << 4)
            length = (b2 & 0x0F) + 3
            for k in range(length):
                b = ring[(offset + k) & (RING - 1)]
                out.append(b)
                ring[r] = b; r = (r + 1) & (RING - 1)
                if len(out) >= out_size:
                    break
    return bytes(out[:out_size])


def parse_block(data, off):
    """Return (decomp_size, comp_size, data_offset) if a valid LZSS header is
    at `off`, else None."""
    if off + 24 > len(data):
        return None
    ver, zero, hsize, magic, dsize, csize = struct.unpack_from(">6I", data, off)
    if magic != MAGIC:
        return None
    return dsize, csize, off + hsize


if __name__ == "__main__":
    ROM = r"C:\Users\pi\game\xg2.z64"
    with open(ROM, "rb") as f:
        data = f.read()

    # The first block's header is at rom 0x1620 (D_8004BA20).
    hdr = 0x1620
    info = parse_block(data, hdr)
    print(f"Header @ {hdr:#x}: {info}")
    dsize, csize, doff = info
    print(f"  decompressed size = {dsize:#x} ({dsize})")
    print(f"  compressed size   = {csize:#x} ({csize})")
    print(f"  compressed data @ {doff:#x}")

    comp = data[doff:doff + csize]
    out = decompress(comp, dsize)
    print(f"\nDecompressed {len(out):#x} bytes (expected {dsize:#x})")
    jr = out.count(b"\x03\xe0\x00\x08")
    print(f"jr $ra (0x03E00008) count in output: {jr}")

    # peek at first 8 instructions of decompressed code
    print("\nFirst 8 words of decompressed block:")
    for i in range(0, 32, 4):
        w = int.from_bytes(out[i:i+4], "big")
        print(f"  +{i:02x}: {w:08X}")

    with open(r"C:\Users\pi\game\tools\block0.bin", "wb") as f:
        f.write(out)
    print("\nWrote tools/block0.bin")
