import struct,collections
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
print(f"decomp {len(d)} bytes")
print("header u32le[0..0x40]:")
for i in range(0,0x40,4):
    v=u32le(i); seg=v>>24; off=v&0xffffff
    note=""
    if off<len(d) and off>0: note=f" -> in-range off 0x{off:x}"
    print(f"  +0x{i:02x} = 0x{v:08x}{note}")
seg0=u32le(0)&0xffffff
print(f"\nseg0 (part table) = 0x{seg0:x}; geometry tail likely {hex(seg0)}..end")
print(f"region before part table: 0x4 .. 0x{seg0:x} = {seg0-4} bytes (candidate texture data)")
# byte-entropy of the big region vs the geometry tail
import math
def ent(b):
    if not b: return 0
    c=collections.Counter(b); n=len(b)
    return -sum((v/n)*math.log2(v/n) for v in c.values())
print(f"entropy[0x40:0x{seg0:x}] = {ent(d[0x40:seg0]):.2f} bits/byte (8=random/compressed-ish, ~4-6=image)")
print(f"entropy[0x{seg0:x}:end]  = {ent(d[seg0:]):.2f} bits/byte (geometry dlists)")
# scan for RGBA5551 TLUT-looking 32-entry palettes (common: 16 or 256 entries of be16) near start
# and look for any obvious count/offset table at the very start
print("\nfirst 64 bytes hex:")
print(' '.join(f'{x:02x}' for x in d[:64]))
