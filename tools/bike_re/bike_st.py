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
def cs16(o): return struct.unpack_from('>h',d,o)[0]   # BE signed
seg0=cu32(0)&0xffffff; roots=[]
for i in range(64):
    p=cu32(seg0+i*4)
    if (p>>24)!=5: break
    roots.append(p&0xffffff)
gtex={}
seen=set()
# per-texture: collect st of verts used by its direct-st tris
import collections
texinfo={}; texflag={}  # off -> [w,h]
texst=collections.defaultdict(list)  # off -> list of (s,t)
texgen_count=[0]; direct_count=[0]
def walk(o,dep,st):
    # st = dict-ish state: cache(list 64), pal, curtex(off), geom
    if o in seen or dep>32 or o+8>len(d): return
    seen.add(o)
    cache=st['cache']
    while o+8<=len(d):
        w0=cu32(o); w1=cu32(o+4); op=(w0>>24)&0xff
        if op==0xb8: return
        elif op==0x04:
            n=(w0>>10)&0x3f; v0=(w0>>16)&0x3f; src=w1&0xffffff
            for j in range(n):
                if v0+j<64 and src+(j+1)*16<=len(d):
                    a=src+j*16
                    cache[v0+j]=(cs16(a+8),cs16(a+10))  # store st
        elif op in (0xbf,):
            tris=[((w1>>16)&0xff)//2,((w1>>8)&0xff)//2,(w1&0xff)//2]
            emit(tris,cache,st)
        elif op in (0xb1,0xb5):
            emit([((w0>>16)&0xff)//2,((w0>>8)&0xff)//2,(w0&0xff)//2],cache,st)
            emit([((w1>>16)&0xff)//2,((w1>>8)&0xff)//2,(w1&0xff)//2],cache,st)
        elif op==0xbb:  # G_TEXTURE: w1 = sc<<16 | tc
            sc=(w1>>16)&0xffff; tc=w1&0xffff; gtex[(sc,tc)]=gtex.get((sc,tc),0)+1
        elif op==0xb7: st['geom']|=w1
        elif op==0xb6: st['geom']&=~w1
        elif op==0xac: st['pal']=w1&0xffffff
        elif op==0xae:
            off=w1&0xffffff; tw=(w0>>8)&0xff; th=w0&0xff; flag=(w0>>16)&0xff
            if tw>0 and th>0: st['tex']=off; texinfo[off]=(tw,th); texflag[off]=flag
            else: st['tex']=None
        elif op==0x06: walk(w1&0xffffff,dep+1,st)
        o+=8
def emit(tris,cache,st):
    if any(i>=64 or cache[i] is None for i in tris): return
    if st['geom']&0x00040000: texgen_count[0]+=1; return
    direct_count[0]+=1
    if st['tex'] is not None:
        for i in tris: texst[st['tex']].append(cache[i])
for rt in roots:
    walk(rt,0,{'cache':[None]*64,'pal':0,'tex':None,'geom':0})
print("texgen tris",texgen_count[0],"direct tris",direct_count[0])
for off in sorted(texst):
    w,h=texinfo[off]; sts=texst[off]
    ss=[s for s,t in sts]; ts=[t for s,t in sts]
    flg=texflag.get(off,0); print(f"tex@0x{off:x} flag=0x{flg:02x} {w}x{h}: s[{min(ss)}..{max(ss)}] t[{min(ts)}..{max(ts)}]  span_s/{w}={ (max(ss)-min(ss))/32/w:.2f}tex span_t/{h}={(max(ts)-min(ts))/32/h:.2f}tex  n={len(sts)}")
