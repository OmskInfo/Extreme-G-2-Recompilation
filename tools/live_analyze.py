"""Capture XG2 player[0] at high rate while the user drives, then auto-identify
which struct fields are speed / velocity / orientation / surface-normal by
correlating each field against motion derived from the position stream.

Run: python live_analyze.py [seconds]
"""
import ctypes as C, struct, time, sys, math

secs = float(sys.argv[1]) if len(sys.argv) > 1 else 25.0
BASE = 0x5e5f48
WIDTH = 0x140

k = C.WinDLL('kernel32')
class PE(C.Structure):
    _fields_=[('dwSize',C.c_ulong),('cntUsage',C.c_ulong),('pid',C.c_ulong),('a',C.POINTER(C.c_ulong)),
              ('b',C.c_ulong),('c',C.c_ulong),('d',C.c_ulong),('e',C.c_long),('f',C.c_ulong),('exe',C.c_char*260)]
def find_pid():
    snap=k.CreateToolhelp32Snapshot(2,0); e=PE(); e.dwSize=C.sizeof(e)
    pid=0
    if k.Process32First(snap,C.byref(e)):
        while True:
            if e.exe.lower() in (b'xg2_unpacked.exe',b'xg2pc.exe'): pid=e.pid; break
            if not k.Process32Next(snap,C.byref(e)): break
    k.CloseHandle(snap); return pid

pid=find_pid(); print('pid',pid)
h=k.OpenProcess(0x410,False,pid)
def rd(a,n):
    bb=(C.c_char*n)(); c=C.c_size_t()
    return bytes(bb) if k.ReadProcessMemory(h,C.c_void_p(a),bb,n,C.byref(c)) and c.value==n else None

# capture distinct sim states (dedup consecutive identical reads = same 30Hz tick)
samples=[]; last=None; t0=time.time()
while time.time()-t0 < secs:
    d=rd(BASE,WIDTH)
    if d and d!=last:
        samples.append(d); last=d
    time.sleep(0.002)
n=len(samples)
print(f'captured {n} distinct states over {secs}s')
if n<30:
    print('too few (drive during capture!)'); sys.exit()

nf=WIDTH//4
def col(off): return [struct.unpack_from('<f',s,off)[0] for s in samples]
def finite(xs): return all(abs(x)<1e12 and x==x for x in xs)

pos=[ (struct.unpack_from('<f',s,0)[0], struct.unpack_from('<f',s,4)[0], struct.unpack_from('<f',s,8)[0]) for s in samples]
# motion ground-truth per step
vel=[(pos[i+1][0]-pos[i][0],pos[i+1][1]-pos[i][1],pos[i+1][2]-pos[i][2]) for i in range(n-1)]
speed=[math.sqrt(v[0]**2+v[1]**2+v[2]**2) for v in vel]
# turn = angle change between successive velocity vectors (horizontal-ish)
turn=[0.0]
for i in range(1,len(vel)):
    a,b=vel[i-1],vel[i]
    da=math.sqrt(a[0]**2+a[1]**2+a[2]**2); db=math.sqrt(b[0]**2+b[1]**2+b[2]**2)
    if da>1e-3 and db>1e-3:
        dot=(a[0]*b[0]+a[1]*b[1]+a[2]*b[2])/(da*db)
        turn.append(math.acos(max(-1,min(1,dot))))
    else: turn.append(0.0)

def pearson(xs,ys):
    m=min(len(xs),len(ys)); xs=xs[:m]; ys=ys[:m]
    mx=sum(xs)/m; my=sum(ys)/m
    sx=sum((x-mx)**2 for x in xs)**.5; sy=sum((y-my)**2 for y in ys)**.5
    if sx<1e-9 or sy<1e-9: return 0.0
    return sum((x-mx)*(y-my) for x,y in zip(xs,ys))/(sx*sy)

speed_corr=[]; turn_corr=[]; stats=[]
for off in range(0,WIDTH,4):
    c=col(off)
    if not finite(c): stats.append((off,'nonfloat')); continue
    rng=max(c)-min(c)
    cd=[c[i+1] for i in range(n-1)]   # align to vel length (n-1)
    speed_corr.append((abs(pearson(cd,speed)),off,rng,min(c),max(c)))
    turn_corr.append((abs(pearson(cd,turn)),off,rng,min(c),max(c)))
    stats.append((off,rng,min(c),max(c)))

speed_corr.sort(reverse=True); turn_corr.sort(reverse=True)
print(f'\nspeed range over capture: {min(speed):.1f}..{max(speed):.1f} u/step')
print('\n=== TOP fields correlated with SPEED ===')
for cc,off,rng,mn,mx in speed_corr[:10]:
    print(f'  +{off:03x}  corr={cc:.2f}  range={rng:9.2f}  [{mn:.2f}, {mx:.2f}]')
print('\n=== TOP fields correlated with TURNING ===')
for cc,off,rng,mn,mx in turn_corr[:10]:
    print(f'  +{off:03x}  corr={cc:.2f}  range={rng:9.2f}  [{mn:.2f}, {mx:.2f}]')
print('\n=== unit-bounded fields ([-1.1,1.1], likely orientation/normal axes) ===')
for off,*rest in stats:
    if len(rest)==1: continue
    rng,mn,mx=rest
    if -1.1<=mn and mx<=1.1 and rng>0.05:
        print(f'  +{off:03x}  [{mn:+.3f}, {mx:+.3f}]  range={rng:.3f}')
