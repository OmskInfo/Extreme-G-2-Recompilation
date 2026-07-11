import struct,collections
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
# collect 0xac / 0xae / 0xbe commands whose w1 is a seg5 (0x05) pointer
ac=[]; ae=[]; be=[]
for o in range(0,len(d)-8,4):
    w0=u32le(o); w1=u32le(o+4); op=(w0>>24)&0xff
    if (w1>>24)==5:
        off=w1&0xffffff
        if op==0xac: ac.append((o,w0,off))
        elif op==0xae: ae.append((o,w0,off))
    if op==0xbe and w1<0x100: be.append((o,w0,w1))
def uniq(lst,key):
    s={}
    for it in lst: s.setdefault(key(it),[]).append(it)
    return s
print("== 0xae (texture?) by (w0,off) ==")
for k,v in sorted(uniq(ae,lambda t:(t[1],t[2])).items(), key=lambda x:x[0][1]):
    print(f"  w0=0x{k[0]:08x} off=0x{k[1]:x}  x{len(v)}")
print("== 0xac (palette?) by off ==")
for k,v in sorted(uniq(ac,lambda t:t[2]).items()):
    print(f"  off=0x{k:x}  x{len(v)}  (w0s={set(hex(t[1]) for t in v)})")
print("== 0xbe by w1 ==", collections.Counter(t[2] for t in be))
# texture offsets sorted -> infer sizes from gaps
offs=sorted(set(t[2] for t in ae) | set(t[2] for t in ac))
print("\nall tex/pal offsets sorted (gap = size):")
for i,o in enumerate(offs):
    gap = (offs[i+1]-o) if i+1<len(offs) else None
    print(f"  0x{o:x}  gap={hex(gap) if gap else '?'}")
# dump candidate palette @0xd4c (256 be16) coverage + texture @0xf4c first bytes
print("\npalette @0xd4c first 8 be16:", ' '.join(f'{struct.unpack_from(">H",d,0xd4c+i*2)[0]:04x}' for i in range(8)))
print("texture @0xf4c first 16 bytes:", ' '.join(f'{d[0xf4c+i]:02x}' for i in range(16)))
