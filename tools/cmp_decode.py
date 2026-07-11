"""XG2 .cmp model decompressor.

Two .cmp families:
1. bikes/*.cmp  = HEADERLESS N64 LZSS. Layout: u32 decompSize (LE), then the LZSS
   stream from offset 4 (no 'SSZL' container header). Decompresses to an N64
   segment-5-addressed F3DEX model: 0x50 header whose first words are seg-5 pointers
   (0x0500XXXX = offset XXXX into the decompressed buffer), then material descriptors
   (0xc each), 0x28-byte segment matrices, and an F3DEX-style command/dlist stream —
   SAME model family as .pcb objects (see tools/pcb_decode.py).
2. BULK/DATA/*.cmp = standard SSZL/LZSS container (ver=1, hsize=0x18, magic 'SSZL',
   decompSize, compSize, stream) — the rider/character models. Same as the track .bin.

Usage:
  python tools/cmp_decode.py <file.cmp> [out.bin]      # decompress one
  python tools/cmp_decode.py --all openxg2/data/BIKES  # decode a folder, report
"""
import struct, sys, os, glob
sys.path.insert(0, os.path.dirname(__file__))
import lzss

def decompress_cmp(data):
    """Return (decompressed_bytes, kind)."""
    if data[12:16] == b'SSZL':                       # container family
        ver, zero, hs, magic, dsize, csize = struct.unpack_from('<6I', data, 0)
        return lzss.decompress(data[24:24+csize], dsize), 'sszl-lzss'
    # headerless: u32 decompSize then raw LZSS stream
    dsize = struct.unpack_from('<I', data, 0)[0]
    return lzss.decompress(data[4:], dsize), 'headerless-lzss'

def probe(out):
    segptrs = [struct.unpack_from('<I', out, o)[0] for o in (0, 4, 8)]
    seg5 = all((p >> 24) == 5 for p in segptrs)
    return seg5, [p & 0xffffff for p in segptrs]

def main():
    if len(sys.argv) >= 3 and sys.argv[1] == '--all':
        for p in sorted(glob.glob(os.path.join(sys.argv[2], '*.cmp'))):
            d = open(p, 'rb').read()
            try:
                out, kind = decompress_cmp(d)
                seg5, offs = probe(out)
                print("%-16s %-15s in=%6d out=%6d seg5=%s segOffs=%s"
                      % (os.path.basename(p), kind, len(d), len(out), seg5,
                         [hex(o) for o in offs]))
            except Exception as e:
                print("%-16s ERR %s" % (os.path.basename(p), e))
        return
    path = sys.argv[1]
    out, kind = decompress_cmp(open(path, 'rb').read())
    dst = sys.argv[2] if len(sys.argv) > 2 else os.path.splitext(path)[0] + '.model.bin'
    open(dst, 'wb').write(out)
    seg5, offs = probe(out)
    print("%s: %s -> %d bytes (seg5 hdr=%s, segOffs=%s) written %s"
          % (os.path.basename(path), kind, len(out), seg5, [hex(o) for o in offs], dst))

if __name__ == '__main__':
    main()
