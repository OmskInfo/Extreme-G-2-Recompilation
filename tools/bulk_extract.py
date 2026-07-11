import sys, struct, os
sys.path.insert(0,'tools')
import lzss, lhuf

p='C:/Program Files (x86)/Steam/steamapps/common/Extreme-G 2/BULK/DATA/Bulk.bin'
b=open(p,'rb').read()
def u32(o): return struct.unpack_from('<I',b,o)[0]
count=u32(0); f1=u32(4); data_rel=u32(8)
print(f"Bulk.bin: count={count} data_rel=0x{data_rel:x}")
LZSS,LHUF,COPY=0x4c5a5353,0x4c485546,0x434f5059
os.makedirs('bulk_out',exist_ok=True)
prev_end=data_rel
ok=0; fail=0; sizes=[]
for i in range(count):
    d=0xc+i*16
    tag=u32(d); dsize=u32(d+4); csize=u32(d+8); end=u32(d+12)
    start=prev_end
    stream=b[start:start+csize]
    prev_end=end
    try:
        if tag==LZSS: out=bytes(lzss.decompress(stream,dsize))
        elif tag==LHUF: out=bytes(lhuf.decompress(stream,dsize,0))
        elif tag==COPY: out=stream[:dsize]
        else: continue
        if len(out)!=dsize:
            fail+=1; continue
        nm={LZSS:'lzss',LHUF:'lhuf',COPY:'copy'}[tag]
        open(f'bulk_out/blk{i:03d}_{nm}_{dsize}.bin','wb').write(out)
        ok+=1; sizes.append((i,dsize))
    except Exception as e:
        fail+=1
print(f"decompressed {ok}/{count} (fail {fail})")
sizes.sort(key=lambda x:-x[1])
print("biggest blocks (idx,dsize):",[(i,hex(s)) for i,s in sizes[:12]])
