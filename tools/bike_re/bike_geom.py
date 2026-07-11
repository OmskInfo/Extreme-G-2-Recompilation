import struct,collections,glob,os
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

# F3D geometry mode bits
G_ZBUFFER=0x00000001; G_SHADE=0x00000004; G_CULL_FRONT=0x00001000; G_CULL_BACK=0x00002000
G_FOG=0x00010000; G_LIGHTING=0x00020000; G_TEXTURE_GEN=0x00040000; G_TEXTURE_GEN_LINEAR=0x00080000
G_SHADING_SMOOTH=0x00200000

path=r"C:\Users\pi\game\openxg2\data\BIKES\Bike1.cmp"
raw=open(path,'rb').read(); dsize=struct.unpack_from('<I',raw,0)[0]; d=lzss(raw[4:],dsize)
def u32le(o): return struct.unpack_from('<I',d,o)[0]
# scan for geometry-mode set/clear (F3D: 0xB6 clear, 0xB7 set ; F3DEX2: 0xD9 G_GEOMETRYMODE)
gm=collections.Counter()
for o in range(0,len(d)-8,4):
    w0=u32le(o); w1=u32le(o+4); op=(w0>>24)&0xff
    if op in (0xb6,0xb7,0xd9,0xbb):
        gm[(op,w0,w1)]+=1
print("geometry-mode / texture cmds:")
for (op,w0,w1),c in gm.most_common(30):
    tg = "TEXGEN" if (w1 & G_TEXTURE_GEN) or (w0 & G_TEXTURE_GEN) else ""
    lin= "LINEAR" if (w1 & G_TEXTURE_GEN_LINEAR) or (w0 & G_TEXTURE_GEN_LINEAR) else ""
    lit= "LIGHT" if (w1 & G_LIGHTING) or (w0 & G_LIGHTING) else ""
    print(f"  op=0x{op:02x} w0={w0:08x} w1={w1:08x} x{c}  {tg} {lin} {lit}")
