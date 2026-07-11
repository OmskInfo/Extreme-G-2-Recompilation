"""Extract per-track start/finish + checkpoint faces from XG2 .pcb collision meshes.

The collision mesh lives in obj0 of each track .pcb:
  obj0 header: +0x20 = mesh-block file offset, +0x24 = mesh-block DECOMPRESSED size,
               +0x34 = (used for meshStruct base: meshStruct = block + (hdr[0x34]-hdr[0x20]))
The mesh block is LZHUF-compressed. After decompression:
  faceArr offset = u32 at meshStruct+0x38 (block-relative)
  faces are 0x38-byte records:
    +0x00 i32 X, +0x04 i32 Y, +0x08 i32 Z   (world coords, same space as the bike)
    +0x0c..0x10 i16x3 dir (/4096 ~unit surface normal)
    +0x16 u16 flags  -> bit1 (&2) = CHECKPOINT/lap-line face (start/finish + splits)
    +0x18 u16 adjacency link (0x8000 = jump/strip-end)
Faces run until a (0,0,0)/sentinel-ish record; we stop at the first all-zero pos
after some valid faces, or when coords explode.

Usage: python tools/extract_startlines.py [TRACKS_DIR]
"""
import struct, sys, os, glob
sys.path.insert(0, os.path.join(os.path.dirname(__file__)))
from lhuf import decompress

def u32(b,o): return struct.unpack_from('<I',b,o)[0]
def i32(b,o): return struct.unpack_from('<i',b,o)[0]
def i16(b,o): return struct.unpack_from('<h',b,o)[0]
def u16(b,o): return struct.unpack_from('<H',b,o)[0]

def faces_of(path):
    d=open(path,'rb').read()
    mb_off=u32(d,0x20); mb_size=u32(d,0x24)
    h34=u32(d,0x34)
    if mb_off==0 or mb_size==0 or mb_off>=len(d): return None
    mesh=decompress(d[mb_off:], mb_size, 0)
    mstruct = h34 - mb_off          # meshStruct base inside decompressed block
    if mstruct<0 or mstruct+0x3c>len(mesh): mstruct=0
    fa = u32(mesh, mstruct+0x38)
    if fa>=len(mesh): return None
    out=[]
    i=0
    while True:
        o=fa+i*0x38
        if o+0x38>len(mesh): break
        x,y,z=i32(mesh,o),i32(mesh,o+4),i32(mesh,o+8)
        # stop on garbage (coords beyond plausible track extent) after >8 faces
        if i>8 and (abs(x)>1<<24 or abs(y)>1<<24 or abs(z)>1<<24):
            break
        f16=u16(mesh,o+0x16); adj=u16(mesh,o+0x18)
        dy=i16(mesh,o+0xe)
        out.append((i,x,y,z,dy,f16,adj))
        i+=1
    return out

def main():
    tdir = sys.argv[1] if len(sys.argv)>1 else 'openxg2/data/TRACKS'
    for path in sorted(glob.glob(os.path.join(tdir,'*.pcb'))):
        name=os.path.basename(path)
        try:
            faces=faces_of(path)
        except Exception as e:
            print(f"{name}: ERROR {e}"); continue
        if faces is None:
            print(f"{name}: no collision mesh / non-standard layout"); continue
        cps=[f for f in faces if f[5]&2]
        print(f"\n=== {name}: {len(faces)} collision faces, {len(cps)} checkpoint faces (+0x16&2) ===")
        for (idx,x,y,z,dy,f16,adj) in cps:
            print(f"  face[{idx:4d}] pos=({x:8d},{y:7d},{z:8d}) ny={dy:6d} f16=0x{f16:04x} adj=0x{adj:04x}")

if __name__=='__main__':
    main()
