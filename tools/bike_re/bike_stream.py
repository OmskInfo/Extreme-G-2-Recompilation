import struct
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
path=r"C:\Users\pi\game\openxg2\data\BIKES\Bike1.cmp"
raw=open(path,'rb').read(); dsize=struct.unpack_from('<I',raw,0)[0]; d=lzss(raw[4:],dsize)
def cu32(o): return struct.unpack_from('<I',d,o)[0]
seg0=cu32(0)&0xffffff; roots=[]
for i in range(64):
    p=cu32(seg0+i*4)
    if (p>>24)!=5: break
    roots.append(p&0xffffff)
names={0x04:'VTX',0xbf:'TRI1',0xb1:'TRI2',0xb5:'QUAD',0xb8:'ENDDL',0x06:'DL',
       0xac:'PALETTE',0xae:'TEXTURE',0xb6:'CLEARGEOM',0xb7:'SETGEOM',0xbb:'G_TEXTURE',
       0xba:'SETOTHERMODE_L',0xbc:'MOVEWORD',0xbe:'CULLDL',0xfd:'SETTIMG',0xf5:'SETTILE',
       0xf2:'SETTILESIZE',0xf3:'LOADBLOCK',0xf0:'LOADTLUT',0xe8:'RDPFULLSYNC',0xe6:'RDPLOADSYNC',
       0xe7:'RDPPIPESYNC',0xb9:'SETOTHERMODE_H',0xfc:'SETCOMBINE',0xfb:'SETENVCOLOR'}
def dump(o,dep,lim):
    pre='  '*dep
    cnt=0
    while o+8<=len(d) and cnt<lim:
        w0=cu32(o); w1=cu32(o+4); op=(w0>>24)&0xff
        nm=names.get(op,'?')
        print(f"{pre}{o:5x}: {w0:08x} {w1:08x}  {nm}")
        if op==0xb8: break
        if op==0x06: dump(w1&0xffffff,dep+1,40);
        o+=8; cnt+=1
for r in roots[:1]:
    print(f"=== part root @0x{r:x} ===")
    dump(r,0,80)
