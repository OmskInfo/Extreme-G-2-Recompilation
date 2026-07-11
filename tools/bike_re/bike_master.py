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
seg0=u32le(0)&0xffffff
roots=[]
for i in range(64):
    if seg0+i*4+4>len(d): break
    p=u32le(seg0+i*4)
    if (p>>24)!=5: break
    roots.append(p&0xffffff)
rootset=set(roots)
print("seg0=0x%x  roots=%s"%(seg0,[hex(r) for r in roots]))

# scan whole buffer (LE words) for G_DL (0x06) calls into the known roots -> the master list(s)
callers=[]
for o in range(0, len(d)-8, 4):
    w0=u32le(o); w1=u32le(o+4)
    if (w0>>24)==0x06 and (w1&0xffffff) in rootset:
        callers.append(o)
print("\nG_DL-into-root sites: %d"%len(callers), [hex(c) for c in callers[:20]])

# also scan for SETTIMG (0xfd) with a plausible in-range texture offset (seg small, off<len)
timgs=[]
for o in range(0,len(d)-8,4):
    w0=u32le(o); w1=u32le(o+4)
    if (w0>>24)==0xfd:
        seg=w1>>24; off=w1&0xffffff
        if off< len(d) and seg<=8:
            fmt=(w0>>21)&7; siz=(w0>>19)&3
            timgs.append((o,fmt,siz,seg,off))
print("\nplausible SETTIMG sites: %d"%len(timgs))
for o,fmt,siz,seg,off in timgs[:25]:
    print("  @0x%05x fmt=%d siz=%d seg=%d off=0x%05x"%(o,fmt,siz,seg,off))

# dump context around the first caller (the master list) - 16 commands
if callers:
    NAMES={0x04:'VTX',0xbf:'TRI1',0xb1:'TRI2',0x06:'DL',0xb8:'ENDDL',0xfd:'SETTIMG',
           0xf5:'SETTILE',0xf0:'LOADTLUT',0xf2:'TILESIZE',0xf3:'LOADBLK',0xfc:'COMBINE',
           0xbb:'TEXTURE',0xe6:'LDSYNC',0xe7:'PIPESYNC',0xf8:'unk',0x00:'NOOP'}
    c=callers[0]
    start=max(0,c-8*10)
    print("\ncontext around first master caller @0x%05x:"%c)
    for o in range(start, c+8*4, 8):
        w0=u32le(o); w1=u32le(o+4); op=(w0>>24)&0xff
        print("   @0x%05x %08x %08x  %s"%(o,w0,w1,NAMES.get(op,'?')))
