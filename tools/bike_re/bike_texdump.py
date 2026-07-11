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
# walk dlists collecting 0xac(palette) + 0xae(tex) like the engine does (LE words)
seg0=cu32(0)&0xffffff; roots=[]
for i in range(64):
    p=cu32(seg0+i*4)
    if (p>>24)!=5: break
    roots.append(p&0xffffff)
seen=set(); texs=[]; pal=[0]
def walk(o,dep,pal):
    if o in seen or dep>32 or o+8>len(d): return
    seen.add(o)
    while o+8<=len(d):
        w0=cu32(o); w1=cu32(o+4); op=(w0>>24)&0xff
        if op==0xb8: return
        elif op==0xac: pal[0]=w1&0xffffff
        elif op==0xae:
            off=w1&0xffffff; tw=(w0>>8)&0xff; th=w0&0xff
            # dedup by (offset,palette) -- the SAME bitmap can legitimately be reused with a
            # DIFFERENT palette elsewhere (recolored parts); offset-only dedup kept the FIRST
            # palette seen and silently wrong-colored every later reuse. Also reject offsets that
            # fall outside the decompressed buffer (garbage 0x0e/0xae mis-parses as false hits).
            if tw>0 and th>0 and off+tw*th<=len(d) and pal[0]+512<=len(d) and not any(t[0]==off and t[3]==pal[0] for t in texs):
                texs.append((off,tw,th,pal[0]))
        elif op==0x06: walk(w1&0xffffff,dep+1,pal)
        o+=8
for rt in roots: walk(rt,0,pal)
print("textures:",len(texs))
# build a montage PPM
def decode(off,w,h,paloff):
    px=[]
    for p in range(w*h):
        idx=d[off+p] if off+p<len(d) else 0
        po=paloff+idx*2
        v=(d[po]<<8)|d[po+1] if po+1<len(d) else 0
        r=((v>>11)&31)*255//31; g=((v>>6)&31)*255//31; b=((v>>1)&31)*255//31
        px.append((r,g,b))
    return px
cell=64; cols=4; rows=(len(texs)+cols-1)//cols
W=cols*cell; H=rows*cell
img=[[(20,20,20)]*W for _ in range(H)]
for ti,(off,w,h,po) in enumerate(texs):
    px=decode(off,w,h,po); cx=(ti%cols)*cell; cy=(ti//cols)*cell
    for y in range(cell):
        for x in range(cell):
            sx=min(w-1,x*w//cell); sy=min(h-1,y*h//cell)
            img[cy+y][cx+x]=px[sy*w+sx]
    print(f"  tex{ti}: off=0x{off:x} {w}x{h} pal=0x{po:x}")
with open("bike_texmontage.ppm","wb") as f:
    f.write(b"P6\n%d %d\n255\n"%(W,H))
    for row in img:
        for (r,g,b) in row: f.write(bytes((r,g,b)))
print("wrote bike_texmontage.ppm",W,H)
