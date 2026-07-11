"""Extract a printable triangle mesh from an XG2 bike/rider .cmp by walking its F3DEX
display lists. Outputs welded OBJ + binary STL.

F3DEX1 (big-endian), verified on Bike1:
  G_VTX 0x04: n=(w0>>10)&0x3f verts from seg5 (w1); v0=(w0>>16)&0x3f; vtx=BE s16 x,y,z @0/2/4 (stride16)
  G_TRI1 0xBF: tri = w1 bytes /2 ;  G_TRI2 0xB1 / G_QUAD 0xB5: triA=w0 low24/2, triB=w1 low24/2
  G_DL 0x06: recurse seg5(w1) ;  G_ENDDL 0xB8: stop ;  others: skip 8.
The model is built from 13 part dlists (seg ptr table @hdr+0) but SEVERAL are LOD copies of the
same sub-object; merging all stacks offset shells (lumpy). Default mode keeps the highest-detail
LOD per spatial group (--best-lod). Use --all-parts to merge everything, --part N for one part.

Usage:
  python tools/cmp_to_mesh.py BIKES/Bike1.cmp out [--scale-mm 80] [--best-lod|--all-parts|--part N]
"""
import struct, sys, os
sys.path.insert(0, os.path.dirname(__file__))
import lzss

def load_model(path):
    d=open(path,'rb').read()
    if d[12:16]==b'SSZL':
        ver,z,hs,mg,ds,cs=struct.unpack_from('<6I',d,0); return lzss.decompress(d[24:24+cs],ds)
    return lzss.decompress(d[4:], struct.unpack_from('<I',d,0)[0])

def part_roots(buf):
    u32=lambda o: struct.unpack_from('<I',buf,o)[0]
    seg0=u32(0)&0xffffff; roots=[]
    for i in range(64):
        p=u32(seg0+i*4)
        if (p>>24)!=5: break
        roots.append(p&0xffffff)
    return roots

def walk_roots(buf, roots):
    """Walk the given part roots -> (verts list of (x,y,z), tris list of (i,i,i))."""
    u32=lambda o: struct.unpack_from('<I',buf,o)[0]
    s16=lambda o: struct.unpack_from('>h',buf,o)[0]
    verts=[]; tris=[]; weld={}; cache=[None]*64; seen=set()
    def gv(a):
        k=(s16(a),s16(a+2),s16(a+4)); i=weld.get(k)
        if i is None: i=len(verts); verts.append(k); weld[k]=i
        return i
    def emit(a,b,c):
        if a<64 and b<64 and c<64 and cache[a] is not None and cache[b] is not None and cache[c] is not None:
            ia,ib,ic=cache[a],cache[b],cache[c]
            if ia!=ib and ib!=ic and ia!=ic: tris.append((ia,ib,ic))
    def walk(o,dep=0):
        if o in seen or dep>32 or o+8>len(buf): return
        seen.add(o)
        while o+8<=len(buf):
            w0=u32(o); w1=u32(o+4); op=(w0>>24)&0xff
            if op==0xb8: return
            elif op==0x04:
                n=(w0>>10)&0x3f; v0=(w0>>16)&0x3f; src=w1&0xffffff
                for j in range(n):
                    if v0+j<64 and src+(j+1)*16<=len(buf): cache[v0+j]=gv(src+j*16)
            elif op==0xbf: emit((w1>>16&0xff)//2,(w1>>8&0xff)//2,(w1&0xff)//2)
            elif op in (0xb1,0xb5):
                emit((w0>>16&0xff)//2,(w0>>8&0xff)//2,(w0&0xff)//2)
                emit((w1>>16&0xff)//2,(w1>>8&0xff)//2,(w1&0xff)//2)
            elif op==0x06: walk(w1&0xffffff,dep+1)
            o+=8
    for r in roots: walk(r)
    return verts, tris

def extent(verts,tris):
    pts=[verts[i] for t in tris for i in t]
    if not pts: return (0,0,0)
    xs=[p[0] for p in pts];ys=[p[1] for p in pts];zs=[p[2] for p in pts]
    return (max(xs)-min(xs),max(ys)-min(ys),max(zs)-min(zs))

def best_lod_roots(buf, roots):
    """Group parts by rounded bbox-extent; keep the highest-tri part per group."""
    groups={}
    for r in roots:
        v,t=walk_roots(buf,[r])
        if not t: continue
        ex=extent(v,t); key=tuple(round(e/2000) for e in ex)   # ~quantized size
        if key not in groups or len(t)>groups[key][1]: groups[key]=(r,len(t))
    return [g[0] for g in groups.values()]

def compact(verts,tris):
    used=sorted({i for t in tris for i in t}); rm={o:n for n,o in enumerate(used)}
    return [verts[i] for i in used],[(rm[a],rm[b],rm[c]) for a,b,c in tris]

def write_obj(p,verts,tris,sc):
    with open(p,'w') as f:
        for x,y,z in verts: f.write("v %.4f %.4f %.4f\n"%(x*sc,y*sc,z*sc))
        for a,b,c in tris: f.write("f %d %d %d\n"%(a+1,b+1,c+1))
def write_stl(p,verts,tris,sc):
    with open(p,'wb') as f:
        f.write(b'\0'*80); f.write(struct.pack('<I',len(tris)))
        for a,b,c in tris:
            q=[(verts[i][0]*sc,verts[i][1]*sc,verts[i][2]*sc) for i in (a,b,c)]
            ux,uy,uz=(q[1][j]-q[0][j] for j in range(3)); vx,vy,vz=(q[2][j]-q[0][j] for j in range(3))
            nx,ny,nz=uy*vz-uz*vy,uz*vx-ux*vz,ux*vy-uy*vx; l=(nx*nx+ny*ny+nz*nz)**0.5 or 1
            f.write(struct.pack('<3f',nx/l,ny/l,nz/l))
            for w in q: f.write(struct.pack('<3f',*w))
            f.write(struct.pack('<H',0))

def main():
    if len(sys.argv)<2: print(__doc__); return 1
    path=sys.argv[1]; args=sys.argv[2:]
    base=args[0] if args and not args[0].startswith('--') else os.path.splitext(path)[0]
    scale_mm=float(args[args.index('--scale-mm')+1]) if '--scale-mm' in args else None
    buf=load_model(path); roots=part_roots(buf)
    if '--all-parts' in args: sel=roots; mode='all-parts'
    elif '--part' in args: sel=[roots[int(args[args.index('--part')+1])]]; mode='part'
    else: sel=best_lod_roots(buf,roots); mode='best-lod'
    verts,tris=walk_roots(buf,sel)
    if not tris: print("no geometry"); return 1
    verts,tris=compact(verts,tris)
    ex=extent(verts,tris); big=max(ex) or 1
    # --world: authentic N64 model->world scale (raw cmp verts are 8-bit fixed point, /256).
    if '--world' in args: sc=1.0/256.0
    elif scale_mm: sc=scale_mm/big
    else: sc=1.0
    write_obj(base+'.obj',verts,tris,sc); write_stl(base+'.stl',verts,tris,sc)
    print("%s [%s]: %d verts, %d tris, extent=%s -> %s.obj/.stl%s"%(
        os.path.basename(path),mode,len(verts),len(tris),ex,base,
        (" (%.0fmm)"%scale_mm if scale_mm else "")))
    return 0

if __name__=='__main__': sys.exit(main())
