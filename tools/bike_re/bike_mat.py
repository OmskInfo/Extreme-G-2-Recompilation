import struct, sys, collections
path = sys.argv[1] if len(sys.argv)>1 else r"C:\Users\pi\game\openxg2\data\BIKES\Bike1.cmp"
raw = open(path,'rb').read()
dsize = struct.unpack_from('<I', raw, 0)[0]; comp = raw[4:]
def lzss(comp, outsize):
    ring=bytearray(4096); out=bytearray(); r=0xFEE; src=0; flags=0; nbits=0
    while len(out)<outsize and src<len(comp):
        if nbits==0: flags=comp[src]; src+=1; nbits=8
        bit=flags&1; flags>>=1; nbits-=1
        if bit: b=comp[src]; src+=1; out.append(b); ring[r]=b; r=(r+1)&4095
        else:
            if src+1>=len(comp): break
            b1=comp[src]; b2=comp[src+1]; src+=2
            off=b1|((b2&0xF0)<<4); ln=(b2&0x0F)+3
            for k in range(ln):
                if len(out)>=outsize: break
                b=ring[(off+k)&4095]; out.append(b); ring[r]=b; r=(r+1)&4095
    return bytes(out)
d = lzss(comp, dsize)
def u32le(o): return struct.unpack_from('<I', d, o)[0]
seg0 = u32le(0)&0xffffff
roots=[]
for i in range(64):
    if seg0+i*4+4>len(d): break
    p=u32le(seg0+i*4)
    if (p>>24)!=5: break
    roots.append(p&0xffffff)

FMT={0:'RGBA',1:'YUV',2:'CI',3:'IA',4:'I'}; SIZ={0:'4b',1:'8b',2:'16b',3:'32b'}
mats=collections.Counter()      # (fmt,siz,w,h,texoff,paloff) -> tri count
seen=set()
cur={}                          # GLOBAL RDP texture state (persists across dlist calls, like hw)
def walk(o,dep,_st=None):
    if o<0 or o+8>len(d) or dep>32 or o in seen: return
    seen.add(o)
    while o+8<=len(d):
        w0=struct.unpack_from('<I',d,o)[0]; w1=struct.unpack_from('<I',d,o+4)[0]
        op=(w0>>24)&0xff
        if op==0xb8: return
        elif op==0xfd:  # SETTIMG
            cur['fmt']=(w0>>21)&7; cur['siz']=(w0>>19)&3; cur['timg']=w1&0xffffff
        elif op==0xf0:  # LOADTLUT -> the preceding SETTIMG was the palette
            cur['palt']=cur.get('timg',0)
        elif op==0xf2:  # SETTILESIZE
            uls=(w0>>12)&0xfff; ult=w0&0xfff; lrs=(w1>>12)&0xfff; lrt=w1&0xfff
            cur['w']=((lrs-uls)>>2)+1; cur['h']=((lrt-ult)>>2)+1
        elif op in (0xbf,0xb1,0xb5):  # TRI1/TRI2/QUAD -> count tris under current material
            ntri = 1 if op==0xbf else 2
            key=(FMT.get(cur.get('fmt',-1),'?'),SIZ.get(cur.get('siz',-1),'?'),
                 cur.get('w','?'),cur.get('h','?'),hex(cur.get('timg',0)),hex(cur.get('palt',0)))
            mats[key]+=ntri
        elif op==0x06: walk(w1&0xffffff,dep+1)
        o+=8

for r in roots: walk(r,0)
print(f"{path}: {len(d)} bytes, {len(roots)} roots")
print(f"{len(mats)} unique materials (fmt,siz,w,h,texoff,paloff) -> tri count:")
for k,c in mats.most_common(30):
    print(f"  {k}  tris={c}")
