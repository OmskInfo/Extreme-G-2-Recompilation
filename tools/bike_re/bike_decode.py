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
PAL=0xd4c
def pal(i):
    v=struct.unpack_from(">H",d,PAL+i*2)[0]
    r=((v>>11)&31)*255//31; g=((v>>6)&31)*255//31; b=((v>>1)&31)*255//31
    return (r,g,b)
def write_bmp(name,w,h,px):
    row=(w*3+3)&~3; pad=row-w*3; data=bytearray()
    for y in range(h-1,-1,-1):
        for x in range(w): r,g,b=px[y*w+x]; data+=bytes((b,g,r))
        data+=b'\0'*pad
    hdr=b'BM'+struct.pack('<IHHI',54+len(data),0,0,54)+struct.pack('<IiiHHIIiiII',40,w,h,1,24,0,len(data),2835,2835,0,0)
    open(name,'wb').write(hdr+data)
OUT=r"C:\Users\pi\AppData\Local\Temp\claude\c--Users-pi-game\a25f270f-f36b-4f83-a36a-c7edb7eaa1f6\scratchpad"
tex=[(0xf4c,96,22),(0x178c,88,55),(0x2d5c,32,32),(0x3a6c,64,16),(0x428c,48,64)]
# build a contact sheet (max w, stacked)
import os
maxw=max(t[1] for t in tex); toth=sum(t[2]+2 for t in tex)
sheet=[(30,30,40)]*(maxw*toth); y0=0
for off,w,h in tex:
    for y in range(h):
        for x in range(w):
            idx=d[off+y*w+x]
            sheet[(y0+y)*maxw+x]=pal(idx)
    y0+=h+2
write_bmp(os.path.join(OUT,"bike_tex.bmp"),maxw,toth,sheet)
print("wrote bike_tex.bmp (%dx%d): textures"%(maxw,toth), [(hex(o),w,h) for o,w,h in tex])
