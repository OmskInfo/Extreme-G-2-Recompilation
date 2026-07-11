import struct, sys, collections

path = sys.argv[1] if len(sys.argv)>1 else r"C:\Users\pi\game\openxg2\data\BIKES\Bike1.cmp"
raw = open(path,'rb').read()

# headerless BIKES: dsize = u32le(0), data @4 (matches bike_drive.c load_cmp)
dsize = struct.unpack_from('<I', raw, 0)[0]; doff=4
comp = raw[doff:]

def lzss(comp, outsize):
    ring=bytearray(4096); out=bytearray(); r=0xFEE; src=0; flags=0; nbits=0
    while len(out)<outsize and src<len(comp):
        if nbits==0: flags=comp[src]; src+=1; nbits=8
        bit=flags&1; flags>>=1; nbits-=1
        if bit:
            b=comp[src]; src+=1; out.append(b); ring[r]=b; r=(r+1)&4095
        else:
            if src+1>=len(comp): break
            b1=comp[src]; b2=comp[src+1]; src+=2
            off=b1|((b2&0xF0)<<4); ln=(b2&0x0F)+3
            for k in range(ln):
                if len(out)>=outsize: break
                b=ring[(off+k)&4095]; out.append(b); ring[r]=b; r=(r+1)&4095
    return bytes(out)

d = lzss(comp, dsize)
print(f"{path}: comp {len(raw)} -> decomp {len(d)} (dsize {dsize})")

def u32(o): return struct.unpack_from('<I', d, o)[0]
def s16be(o): return struct.unpack_from('>h', d, o)[0]

seg0 = u32(0)&0xffffff
roots=[]
for i in range(64):
    if seg0+i*4+4>len(d): break
    p=u32(seg0+i*4)
    if (p>>24)!=5: break
    roots.append(p&0xffffff)
print("part roots:", [hex(r) for r in roots])

opcount=collections.Counter()
settimg=[]; verts_seen=[]
seen=set()
def walk(o,dep):
    if o<0 or o+8>len(d) or dep>32 or o in seen: return
    seen.add(o)
    while o+8<=len(d):
        w0=struct.unpack_from('<I',d,o)[0]   # engine reads command words LITTLE-endian (cu32)
        w1=struct.unpack_from('<I',d,o+4)[0]
        op=(w0>>24)&0xff
        opcount[op]+=1
        if op==0xb8: return                                  # G_ENDDL
        elif op==0xfd:  # G_SETTIMG  (texture image)
            settimg.append((w0,w1))
        elif op==0x04:  # G_VTX
            n=(w0>>10)&0x3f; src=w1&0xffffff
            for j in range(n):
                a=src+j*16
                if a+16<=len(d) and len(verts_seen)<6:
                    x,y,z=s16be(a),s16be(a+2),s16be(a+4)
                    s,t=s16be(a+8),s16be(a+10)
                    r,g,b,al=d[a+12],d[a+13],d[a+14],d[a+15]
                    verts_seen.append((x,y,z,s,t,r,g,b,al))
        elif op==0x06: walk(w1&0xffffff,dep+1)               # G_DL
        o+=8

for r in roots: walk(r,0)
# also walk whole thing isn't needed; roots cover it

names={0x04:'VTX',0xbf:'TRI1',0xb1:'TRI2',0xb5:'QUAD',0x06:'DL',0xb8:'ENDDL',
       0xfd:'SETTIMG',0xf5:'SETTILE',0xf0:'LOADTLUT',0xf2:'SETTILESIZE',0xf3:'LOADBLOCK',
       0xf4:'LOADTILE',0xfc:'SETCOMBINE',0xfb:'ENVCOLOR',0xfa:'PRIMCOLOR',0xe8:'TEXFILT?',
       0xbb:'TEXTURE',0xb6:'CLEARGEOM',0xb7:'SETGEOM',0xe6:'RDPLOADSYNC',0xe7:'RDPPIPESYNC',
       0xe9:'FULLSYNC',0x00:'NOOP',0xfe:'unk_fe',0xff:'unk_ff'}
print("\nopcodes:")
for op,c in opcount.most_common():
    print(f"  0x{op:02x} {names.get(op,'?'):12s} x{c}")
print(f"\nG_SETTIMG (texture-image sets): {len(settimg)}")
for w0,w1 in settimg[:8]:
    fmt=(w0>>21)&7; siz=(w0>>19)&3
    print(f"  w0={w0:08x} fmt={fmt} siz={siz}  imgaddr=0x{w1:08x} (seg {w1>>24} off 0x{w1&0xffffff:x})")
print("\nsample vertices (x,y,z, s,t, r,g,b,a):")
for v in verts_seen: print("  ", v)
