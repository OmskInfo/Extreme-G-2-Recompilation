"""Extract a per-track BULK/DATA/<track>.bin:
 - decompress (24-byte LZSS/LHUF/COPY block header)
 - parse the sub-block directory (12-byte entries: offset,size,flags; the
   directory length = block0.offset)
 - block 0 = object/entity placement records (dumped raw)
 - each 4096-byte block = a 64x32 RGB565 sky/backdrop texture page -> PNG

Usage: python bin_extract.py <path.bin> <outdir>
"""
import sys, struct, os, zlib
sys.path.insert(0, '.')
from lzss import decompress as lzss_dec
from lhuf import decompress as lhuf_dec

def write_png(path, w, h, rgba):
    def ch(t, da):
        c = t + da
        return struct.pack('>I', len(da)) + c + struct.pack('>I', zlib.crc32(c) & 0xffffffff)
    raw = bytearray()
    for y in range(h):
        raw.append(0); raw += rgba[y*w*4:(y+1)*w*4]
    open(path, 'wb').write(b'\x89PNG\r\n\x1a\n'
        + ch(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 6, 0, 0, 0))
        + ch(b'IDAT', zlib.compress(bytes(raw), 9)) + ch(b'IEND', b''))

def decode_bin(path):
    b = open(path, 'rb').read()
    ver, zero, hs, tag, ds, cs = struct.unpack_from('<IIIIII', b, 0)
    stream = b[hs:]
    if tag == 0x4C5A5353:    # LZSS
        return lzss_dec(stream, ds)
    if tag == 0x4C485546:    # LHUF
        return lhuf_dec(stream, ds, 0)
    if tag == 0x434F5059:    # COPY
        return stream[:ds]
    raise ValueError(f"unknown codec 0x{tag:x}")

def rgb565(b0, b1):
    v = b0 | (b1 << 8)
    return ((v >> 11) & 0x1f) * 255 // 31, ((v >> 5) & 0x3f) * 255 // 63, (v & 0x1f) * 255 // 31

def main():
    path, outdir = sys.argv[1], sys.argv[2]
    os.makedirs(outdir, exist_ok=True)
    name = os.path.splitext(os.path.basename(path))[0]
    d = decode_bin(path)
    dir_len = struct.unpack_from('<I', d, 0)[0]   # = block0 offset = directory size
    ndir = dir_len // 12
    blocks = []
    for i in range(ndir):
        off, sz, fl = struct.unpack_from('<III', d, i * 12)
        if off + sz > len(d) or sz == 0:
            break
        blocks.append((off, sz, fl))
    sky = 0
    for i, (off, sz, fl) in enumerate(blocks):
        blk = d[off:off+sz]
        if i == 0:
            open(os.path.join(outdir, f"{name}_block0_objects.bin"), 'wb').write(blk)
            continue
        if sz == 4096:  # 64x32 RGB565 sky page
            rgba = bytearray(64*32*4)
            for p in range(64*32):
                R, G, B = rgb565(blk[p*2], blk[p*2+1])
                rgba[p*4:p*4+4] = bytes((R, G, B, 255))
            write_png(os.path.join(outdir, f"{name}_sky{i}.png"), 64, 32, rgba)
            sky += 1
        else:
            open(os.path.join(outdir, f"{name}_block{i}_{sz}.bin"), 'wb').write(blk)
    print(f"{name}: {len(blocks)} blocks (block0={blocks[0][2] if blocks else '-'} objects, {sky} sky pages)")

if __name__ == '__main__':
    main()
