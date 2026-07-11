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
def u16le(o): return struct.unpack_from('<H',d,o)[0]
def s16le(o): return struct.unpack_from('<h',d,o)[0]
t1=u32le(0)&0xffffff; t2=u32le(4)&0xffffff; t3=u32le(8)&0xffffff
print(f"tables: parts=0x{t1:x}  T2=0x{t2:x}  T3=0x{t3:x}  end=0x{len(d):x}")
def dump(name,start,end):
    print(f"\n== {name} 0x{start:x}..0x{end:x} ({end-start} bytes) ==")
    for o in range(start,min(end,start+0x120),4):
        v=u32le(o); seg=v>>24; off=v&0xffffff
        tag=f" seg5->0x{off:x}" if seg==5 and off<len(d) else (f" ->0x{off:x}" if 0<off<len(d) else "")
        print(f"  +0x{o:04x}: {v:08x}  u16=({u16le(o)},{u16le(o+2)}){tag}")
dump("PARTS(t1)",t1,t2)
dump("T2",t2,t3)
dump("T3",t3,len(d))
# also peek the start of the texture data region
print("\ntexture region start 0x40 (first 48 bytes as be16 = RGBA5551 candidates):")
print(' '.join(f'{struct.unpack_from(">H",d,0x40+i*2)[0]:04x}' for i in range(24)))
