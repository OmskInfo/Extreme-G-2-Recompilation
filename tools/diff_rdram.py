import sys, re
# Byte-level 1:1 diff of the loaded TRACK DATA between the recomp port and mupen64plus.
# Inputs: xg2_data/port_rdram.bin(+.txt) and tools/mupen_oracle/Release/xg2_rdram_mupen.bin(+.txt)
# Both files are 8MB of logical words in host order (see the dumpers).
#
# The verdict question: is the map/route data read 100% correctly by the port?
#  - mesh region (c8+0x38 pointer, 0x38-stride triangle records): geometry fields (+0..+0x1E:
#    vtx ints, normals, flags, links) must be IDENTICAL. Lighting fields are per-frame dynamic
#    (mesh-lighting flood-fill) and are allowed to differ.
#  - collision source blob (D_80174BF8 +0x84).
# Everything else (racer state, heaps, framebuffers) is dynamic -> summarized only.

def load(binp, txtp):
    d = open(binp, 'rb').read()
    mani = {}
    for l in open(txtp):
        m = re.match(r'(\w[\w+()0-9a-fx]*)=([0-9A-Fa-f ]+)', l.strip())
        if m: mani[m.group(1)] = m.group(2).split()[0]
    return d, mani

port, pmani = load('xg2_data/port_rdram.bin', 'xg2_data/port_rdram.txt')
mup,  mmani = load('tools/mupen_oracle/Release/xg2_rdram_mupen.bin', 'tools/mupen_oracle/Release/xg2_rdram_mupen.txt')
print("port manifest:", pmani)
print("mupen manifest:", mmani)

def off(addr_hex):
    return int(addr_hex, 16) & 0x1FFFFFFF

# ---- global summary: differing ranges over the whole 8MB ----
N = len(port)
diffs = []
i = 0
while i < N:
    if port[i] != mup[i]:
        j = i
        while j < N and (port[j] != mup[j] or (j - i) < 16 and any(port[k] != mup[k] for k in range(j, min(j+16, N)))):
            j += 1
        diffs.append((i, j))
        i = j
    else:
        i += 1
same = N - sum(b - a for a, b in diffs)
print(f"\nglobal: {len(diffs)} differing ranges, {same}/{N} bytes identical ({100.0*same/N:.2f}%)")
big = sorted(diffs, key=lambda r: r[1]-r[0], reverse=True)[:15]
for a, b in sorted(big):
    print(f"  0x{0x80000000+a:08X}..0x{0x80000000+b:08X}  ({b-a} bytes)")

# ---- mesh region field-level analysis ----
pm, mm = pmani.get('mesh(c8+0x38)'), mmani.get('mesh(c8+0x38)')
if pm and mm and int(pm,16) >= 0x80000000 and int(mm,16) >= 0x80000000:
    po, mo = off(pm), off(mm)
    print(f"\nmesh base: port=0x{pm} mupen=0x{mm}" + ("  (SAME ADDR)" if po == mo else "  (DIFFERENT ADDR - comparing relative)"))
    STRIDE = 0x38
    # scan up to 24000 tris or until both sides go out of plausible data
    from collections import Counter
    fielddiff = Counter()
    tris_checked = 0
    tris_diff = 0
    first_geo = []
    for t in range(24000):
        pb = port[po + t*STRIDE : po + (t+1)*STRIDE]
        mb = mup [mo + t*STRIDE : mo + (t+1)*STRIDE]
        if len(pb) < STRIDE or len(mb) < STRIDE: break
        tris_checked += 1
        if pb == mb: continue
        tris_diff += 1
        for k in range(STRIDE):
            if pb[k] != mb[k]:
                fielddiff[k] += 1
                if k <= 0x1E and len(first_geo) < 10:
                    first_geo.append((t, k, pb[k], mb[k]))
    print(f"mesh: {tris_checked} records compared, {tris_diff} records differ")
    print("per-field diff histogram (offset within 0x38 record -> count):")
    for k in sorted(fielddiff):
        tag = "GEOMETRY/LINK" if k <= 0x1E else "lighting/dyn?"
        print(f"  +0x{k:02X}: {fielddiff[k]:6d}  [{tag}]")
    if first_geo:
        print("FIRST GEOMETRY DIFFS (tri, off, port, mupen):")
        for g in first_geo: print("  ", g)
    else:
        print("NO geometry/link-field diffs in the mesh -> map geometry read 100% correctly")
else:
    print("\nmesh pointer missing in a manifest - cannot do field analysis")

# ---- collision source blob ----
pc, mc = pmani.get('coll(trk+0x84)'), mmani.get('coll(trk+0x84)')
if pc and mc and int(pc,16) >= 0x80000000 and int(mc,16) >= 0x80000000:
    po, mo = off(pc), off(mc)
    W = 0x40000
    pb, mb = port[po:po+W], mup[mo:mo+W]
    nd = sum(1 for a, b in zip(pb, mb) if a != b)
    print(f"\ncoll blob (trk+0x84): first 0x{W:X} bytes: {nd} bytes differ" + (" -> IDENTICAL" if nd == 0 else ""))
