"""Extract a Bulk.bin-style CLUSTER archive:
 header [count, 0, data_rel] then count x 16-byte descriptors [tag,dsize,csize,end_off];
 data at +data_rel, blocks consecutive (end_off = cumulative end of each block).
Decompresses every entry (LZSS/LHUF/COPY) to <out>/blkNNN.bin and prints a classification.

Usage: python bulk_cluster_extract.py <Bulk.bin> <outdir>
"""
import sys, struct, os
sys.path.insert(0, '.')
from lzss import decompress as lzss_dec
from lhuf import decompress as lhuf_dec

def main():
    path, outdir = sys.argv[1], sys.argv[2]
    os.makedirs(outdir, exist_ok=True)
    b = open(path, 'rb').read()
    count, zero, data_rel = struct.unpack_from('<III', b, 0)
    print(f"cluster: count={count} data_rel=0x{data_rel:x} filesize={len(b)}")
    descs = []
    for i in range(count):
        tag, dsize, csize, end_off = struct.unpack_from('<IIII', b, 12 + i*16)
        descs.append((tag, dsize, csize, end_off))
    from collections import Counter
    kinds = Counter()
    prev_end = data_rel
    ok = 0
    for i, (tag, dsize, csize, end_off) in enumerate(descs):
        start = prev_end
        comp = b[start:start+csize]
        prev_end = data_rel + end_off if end_off else (start + ((csize + 7) & ~7))
        # actually end_off is cumulative-from-data_rel; next start = data_rel + end_off
        try:
            if tag == 0x4C5A5353:
                d = lzss_dec(comp, dsize); k = 'LZSS'
            elif tag == 0x4C485546:
                d = lhuf_dec(comp, dsize, 0); k = 'LHUF'
            elif tag == 0x434F5059:
                d = comp[:dsize]; k = 'COPY'
            else:
                kinds['?tag'] += 1
                continue
        except Exception as e:
            kinds['FAIL'] += 1
            continue
        # classify by leading bytes
        magic = bytes(d[:4])
        if magic[:4] == b'wahs':
            cls = 'model_wahs'
        elif magic[:3] == b'BMC':
            cls = 'model_bmc'
        else:
            cls = 'data'
        kinds[k] += 1
        kinds[cls] += 1
        open(os.path.join(outdir, f"blk{i:03}_{k}_{cls}_{dsize}.bin"), 'wb').write(d)
        ok += 1
    print(f"extracted {ok}/{count} blocks -> {outdir}")
    print("kinds:", dict(kinds))

if __name__ == '__main__':
    main()
