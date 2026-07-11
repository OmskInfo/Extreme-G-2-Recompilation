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
ptr_t=u32le(4)&0xffffff   # pointer reloc list
tex_t=u32le(8)&0xffffff   # texture reloc list
print(f"ptr_reloc(model+4)=0x{ptr_t:x}  tex_reloc(model+8)=0x{tex_t:x}")

NAMES={0x04:'VTX',0xbf:'TRI1',0xb1:'TRI2',0xb5:'QUAD',0x06:'DL',0xb8:'ENDDL',0xfd:'SETTIMG',
 0xf5:'SETTILE',0xf0:'LOADTLUT',0xf2:'TILESIZE',0xf3:'LOADBLK',0xfc:'COMBINE',0xbb:'TEXTURE',
 0xe6:'LDSYNC',0xe7:'PIPESYNC',0xe8:'TILESYNC',0xf8:'unk',0x00:'NOOP',0xfe:'unk_fe',0xdb:'MOVEWORD',0xda:'MOVEMEM'}
def cmd(o):
    w0=u32le(o); w1=u32le(o+4); op=(w0>>24)&0xff
    return w0,w1,op,NAMES.get(op,'?')

# texture reloc list: u32 entries until 0; each (entry & 0xffffff) = dlist site that gets patched
print("\n== texture reloc entries (model+8 list) ==")
o=tex_t
for i in range(40):
    e=u32le(o); o+=4
    if e==0: break
    site=e&0xffffff
    print(f"  entry {i}: 0x{e:08x} -> site 0x{site:x}")
    # dump 6 commands around the site
    for k in range(-1,5):
        a=site+k*8
        if 0<=a<len(d)-8:
            w0,w1,op,nm=cmd(a)
            extra=""
            if op==0xfd: extra=f"  fmt={(w0>>21)&7} siz={(w0>>19)&3} addr=0x{w1:08x} off=0x{w1&0xffffff:x}"
            if op==0xf2:
                uls=(w0>>12)&0xfff; ult=w0&0xfff; lrs=(w1>>12)&0xfff; lrt=w1&0xfff
                extra=f"  w={((lrs-uls)>>2)+1} h={((lrt-ult)>>2)+1}"
            mark=" <--SITE" if k==0 else ""
            print(f"      @0x{a:05x} {w0:08x} {w1:08x} {nm}{extra}{mark}")
