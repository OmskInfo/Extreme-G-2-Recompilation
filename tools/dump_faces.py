"""Dump a track's collision navigation faces to a flat binary the C engine can mmap.

Reuses the proven LZHUF collision decoder. Output `<track>.faces`:
  magic 'XGF1' (4) | count u32
  then `count` records, each:
    f32 x,y,z         (world coords * 0.01, engine units)
    f32 nx,ny,nz      (unit surface normal, /4096)
    i32 section       (+0x12: -1 default, 0 = START/FINISH segment)
    u32 flags         (+0x16: bit1=checkpoint, bits2/3/4 = route mask)
    u32 adjacency      (+0x18: 0x8000 = jump link)
Usage: python tools/dump_faces.py openxg2/data/TRACKS/aqua1.pcb [out.faces]
"""
import struct, sys, os
sys.path.insert(0, os.path.dirname(__file__))
from lhuf import decompress

u32=lambda b,o: struct.unpack_from('<I',b,o)[0]
i32=lambda b,o: struct.unpack_from('<i',b,o)[0]
i16=lambda b,o: struct.unpack_from('<h',b,o)[0]
u16=lambda b,o: struct.unpack_from('<H',b,o)[0]
SC=0.01

def faces_of(path):
    d=open(path,'rb').read()
    mb_off=u32(d,0x20); mb_size=u32(d,0x24); h34=u32(d,0x34)
    if not mb_off or not mb_size or mb_off>=len(d): return None
    mesh=decompress(d[mb_off:], mb_size, 0)
    mstruct=h34-mb_off
    if mstruct<0 or mstruct+0x3c>len(mesh): mstruct=0
    fa=u32(mesh,mstruct+0x38)
    if fa>=len(mesh): return None
    out=[]; i=0
    while True:
        o=fa+i*0x38
        if o+0x38>len(mesh): break
        x,y,z=i32(mesh,o),i32(mesh,o+4),i32(mesh,o+8)
        if i>8 and (abs(x)>1<<24 or abs(y)>1<<24 or abs(z)>1<<24): break
        nx,ny,nz=i16(mesh,o+0xc)/4096.0,i16(mesh,o+0xe)/4096.0,i16(mesh,o+0x10)/4096.0
        section=i16(mesh,o+0x12); flags=u16(mesh,o+0x16); adj=u16(mesh,o+0x18)
        out.append((x*SC,y*SC,z*SC,nx,ny,nz,section,flags,adj))
        i+=1
    return out

def main():
    path=sys.argv[1] if len(sys.argv)>1 else 'openxg2/data/TRACKS/aqua1.pcb'
    out=sys.argv[2] if len(sys.argv)>2 else os.path.splitext(path)[0]+'.faces'
    faces=faces_of(path)
    if not faces: print("no collision mesh"); return 1
    with open(out,'wb') as f:
        f.write(b'XGF1'); f.write(struct.pack('<I',len(faces)))
        for (x,y,z,nx,ny,nz,sec,fl,adj) in faces:
            f.write(struct.pack('<6f i I I', x,y,z,nx,ny,nz,sec,fl,adj))
    sf=[i for i,r in enumerate(faces) if r[6]==0]
    cp=[i for i,r in enumerate(faces) if r[7]&2]
    print(f"{os.path.basename(path)}: {len(faces)} faces -> {out}")
    print(f"  start/finish(section==0): {sf[:5]}  checkpoints(flag&2): {len(cp)}")
    return 0

if __name__=='__main__': sys.exit(main())
