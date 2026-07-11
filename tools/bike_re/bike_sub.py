import struct,sys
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
NAMES={0x04:'VTX',0xbf:'TRI1',0xb1:'TRI2',0xb5:'QUAD',0x06:'DL',0xb8:'ENDDL',0xfd:'SETTIMG',
 0xf5:'SETTILE',0xf0:'LOADTLUT',0xf2:'TILESIZE',0xf3:'LOADBLK',0xfc:'COMBINE',0xbb:'TEXTURE',
 0xe6:'LDSYNC',0xe7:'PIPESYNC',0xe8:'TILESYNC',0x00:'NOOP',0xbc:'MOVEWD',0xb6:'CLRGEOM',0xb7:'SETGEOM',0xba:'SETOTHL'}
start=int(sys.argv[1],16) if len(sys.argv)>1 else 0x9954
o=start
print(f"sub-dlist @0x{start:x}:")
for i in range(40):
    if o+8>len(d): break
    w0=u32le(o); w1=u32le(o+4); op=(w0>>24)&0xff; nm=NAMES.get(op,'?')
    extra=""
    if op==0xfd: extra=f"  fmt={(w0>>21)&7} siz={(w0>>19)&3}  off=0x{w1&0xffffff:x} (seg{w1>>24})"
    elif op==0xf2:
        uls=(w0>>12)&0xfff; ult=w0&0xfff; lrs=(w1>>12)&0xfff; lrt=w1&0xfff
        extra=f"  w={((lrs-uls)>>2)+1} h={((lrt-ult)>>2)+1}"
    elif op==0xf5:  # SETTILE: fmt,siz,line,tmem,tile,palette,...
        fmt=(w0>>21)&7; siz=(w0>>19)&3; line=(w0>>9)&0x1ff; tmem=w0&0x1ff
        tile=(w1>>24)&7; pal=(w1>>20)&0xf
        extra=f"  fmt={fmt} siz={siz} line={line} tmem={tmem} tile={tile} pal={pal}"
    elif op==0xf0: extra=f"  (count w1=0x{w1:x})"
    elif op==0xf3: extra=f"  LOADBLOCK w0=0x{w0:x} w1=0x{w1:x}"
    elif op==0x04: extra=f"  n={(w0>>10)&0x3f} v0={(w0>>16)&0x3f} src=0x{w1&0xffffff:x}"
    elif op==0x06: extra=f"  -> 0x{w1&0xffffff:x}"
    print(f"  @0x{o:05x} {w0:08x} {w1:08x} {nm}{extra}")
    if op==0xb8: break
    o+=8
