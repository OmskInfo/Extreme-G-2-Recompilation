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
# scan whole buffer for G_TEXTURE (0xbb) and G_SETOTHERMODE/tile (0xba,0xbc,0xbe) commands
gt=collections.Counter()
for o in range(0,len(d)-8,4):
    w0=u32le(o); w1=u32le(o+4); op=(w0>>24)&0xff
    if op==0xbb:  # G_TEXTURE: w0=BB lvl/tile/on, w1 = sc_s<<16 | sc_t
        sc_s=(w1>>16)&0xffff; sc_t=w1&0xffff
        gt[(w0,sc_s,sc_t)]+=1
print("G_TEXTURE (0xbb) commands (w0, sc_s, sc_t) -> count:")
for (w0,ss,st),c in gt.most_common(20):
    on=w0&1; tile=(w0>>8)&7; lvl=(w0>>11)&7
    print(f"  w0=0x{w0:08x} tile={tile} lvl={lvl} on={on}  sc_s=0x{ss:04x} sc_t=0x{st:04x}  x{c}")
# also dump 0xbe (the be000000 00000010 we saw) and 0xba
for opname,op in [("0xbe",0xbe),("0xba",0xba),("0xbc",0xbc)]:
    c=collections.Counter()
    for o in range(0,len(d)-8,4):
        w0=u32le(o); w1=u32le(o+4)
        if (w0>>24)==op: c[(w0,w1)]+=1
    print(f"\n{opname} commands (w0,w1):")
    for (w0,w1),n in c.most_common(6): print(f"  {w0:08x} {w1:08x} x{n}")
