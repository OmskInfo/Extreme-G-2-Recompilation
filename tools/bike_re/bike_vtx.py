import struct
path=r"C:\Users\pi\game\openxg2\data\BIKES\Bike1.cmp"
raw=open(path,'rb').read(); dsize=struct.unpack_from('<I',raw,0)[0]; comp=raw[4:]
def lzss(comp,outsize):
    ring=bytearray(4096); out=bytearray(); r=0xFEE; src=0; flags=0; nbits=0
    while len(out)<outsize and src<len(comp):
        if nbits==0: flags=comp[src]; src+=1; nbits=8
        bit=flags&1; flags>>=1; nbits-=1
        if bit: b=comp[src]; src+=1; out.append(b); ring[r]=b; r=(r+1)&4095
        else:
            if src+1>=len(comp): break
            b1=comp[src]; b2=comp[src+1]; src+=2; off=b1|((b2&0xF0)<<4); ln=(b2&0x0F)+3
            for k in range(ln):
                if len(out)>=outsize: break
                b=ring[(off+k)&4095]; out.append(b); ring[r]=b; r=(r+1)&4095
    return bytes(out)
d=lzss(comp,dsize)
def u32le(o): return struct.unpack_from('<I',d,o)[0]
def s16be(o): return struct.unpack_from('>h',d,o)[0]
seg0=u32le(0)&0xffffff
roots=[]
for i in range(64):
    if seg0+i*4+4>len(d): break
    p=u32le(seg0+i*4)
    if (p>>24)!=5: break
    roots.append(p&0xffffff)

verts={}   # src offset -> (st_nonzero, last4)
seen=set()
def walk(o,dep):
    if o<0 or o+8>len(d) or dep>32 or o in seen: return
    seen.add(o)
    while o+8<=len(d):
        w0=u32le(o); w1=u32le(o+4); op=(w0>>24)&0xff
        if op==0xb8: return
        elif op==0x04:
            n=(w0>>10)&0x3f; src=w1&0xffffff
            for j in range(n):
                a=src+j*16
                if a+16<=len(d): verts[a]=(s16be(a+8),s16be(a+10),d[a+12],d[a+13],d[a+14],d[a+15])
        elif op==0x06: walk(w1&0xffffff,dep+1)
        o+=8
for r in roots: walk(r,0)

n=len(verts); nst=0; nlast=0; samples=[]
for a,(s,t,c0,c1,c2,c3) in verts.items():
    if s or t: nst+=1
    if c0 or c1 or c2 or c3: nlast+=1
for a in list(verts)[:8]: samples.append((hex(a),verts[a]))
print(f"unique vertex records: {n}")
print(f"  with nonzero ST (texcoords): {nst}")
print(f"  with nonzero last-4 (color/normal): {nlast}")
print("samples (st_s,st_t,b12,b13,b14,b15):")
for a,v in samples: print("  ",a,v)
# distribution of last-4 (if normals, values spread; if color, maybe clustered)
from collections import Counter
last4=Counter((c0,c1,c2,c3) for (_,_,c0,c1,c2,c3) in verts.values())
print("top last-4 tuples:", last4.most_common(6))
st=Counter((s,t) for (s,t,_,_,_,_) in verts.values())
print("top ST tuples:", st.most_common(6))
