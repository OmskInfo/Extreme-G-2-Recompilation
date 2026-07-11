"""One-shot capture of XG2 runtime map data (start grid + placed objects + spawn).

The track's object placements are built at race-init (not in the files), so we
read them live: the parsed-object linked list at DAT_0064cae4 (0xaf8 structs,
next ptr @+0xaf0, start pos @+0xae4/ae8/aec, record count @+0x10, records @+0x18
stride 0x68 with type @+0x00), plus the bike struct array @0x6fa080 (stride 0x668).

Run while a race is loaded:  python map_snapshot.py [out.json]
"""
import ctypes as C, struct, sys, json

OBJLIST = 0x0064cae4
BIKE0   = 0x006fa080
BIKESTRIDE = 0x668
SCALE_REC = 16.0   # _DAT_00573d80

k = C.WinDLL('kernel32')
class PE(C.Structure):
    _fields_=[('dwSize',C.c_ulong),('cntUsage',C.c_ulong),('pid',C.c_ulong),('a',C.POINTER(C.c_ulong)),
              ('b',C.c_ulong),('c',C.c_ulong),('d',C.c_ulong),('e',C.c_long),('f',C.c_ulong),('exe',C.c_char*260)]
def find_pid():
    snap=k.CreateToolhelp32Snapshot(2,0); e=PE(); e.dwSize=C.sizeof(e); pid=0
    if k.Process32First(snap,C.byref(e)):
        while True:
            if e.exe.lower() in (b'xg2_unpacked.exe',b'xg2pc.exe'): pid=e.pid; break
            if not k.Process32Next(snap,C.byref(e)): break
    k.CloseHandle(snap); return pid

pid=find_pid()
if not pid:
    print("game not running"); sys.exit(1)
h=k.OpenProcess(0x410,False,pid)
def rd(a,n):
    bb=(C.c_char*n)(); c=C.c_size_t()
    return bytes(bb) if k.ReadProcessMemory(h,C.c_void_p(a),bb,n,C.byref(c)) and c.value==n else None
def u32(a):
    d=rd(a,4); return struct.unpack('<I',d)[0] if d else 0
def f32(a):
    d=rd(a,4); return struct.unpack('<f',d)[0] if d else 0.0

out={'pid':pid,'objects':[],'bikes':[]}

# walk the parsed-object linked list
node=u32(OBJLIST); seen=set();
while node and node not in seen and len(out['objects'])<256:
    seen.add(node)
    sx,sy,sz=f32(node+0xae4),f32(node+0xae8),f32(node+0xaec)
    cnt=u32(node+0x10)
    # record types present
    types=[]
    for i in range(min(cnt,64)):
        t=rd(node+0x18+i*0x68,2)
        if t: types.append(struct.unpack('<h',t)[0])
    out['objects'].append({'addr':hex(node),'start':[sx,sy,sz],'recCount':cnt,
                           'types':types[:24]})
    node=u32(node+0xaf0)

# bike spawn positions (first 8)
for i in range(8):
    base=BIKE0+i*BIKESTRIDE
    px,py,pz=f32(base),f32(base+4),f32(base+8)
    if px==0 and py==0 and pz==0: continue
    out['bikes'].append({'idx':i,'pos':[px,py,pz]})

print(json.dumps(out,indent=2)[:4000])
outpath=sys.argv[1] if len(sys.argv)>1 else 'C:/Users/pi/game/xg2_assets/map_snapshot.json'
json.dump(out,open(outpath,'w'),indent=2)
print("wrote",outpath)
print(f"\n{len(out['objects'])} objects, {len(out['bikes'])} bikes captured")
