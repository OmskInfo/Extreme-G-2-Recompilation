"""XG2 live physics GUI (external, second-monitor).

Reads the running game's player[0] struct over ReadProcessMemory (no ASLR) and
shows every 4-byte field as a float, ~30 Hz, highlighting fields that are CHANGING
so you can map speed / velocity / orientation / surface-normal while you drive.

Run:  python live_gui.py
(no args; auto-finds xg2_unpacked.exe / xg2pc.exe)
"""
import ctypes as C
import struct
import tkinter as tk
import tkinter.font as tkfont

# ---- process / memory ------------------------------------------------------
k = C.WinDLL('kernel32')
TH32CS_SNAPPROCESS = 0x2
PROC = 0x10 | 0x400  # VM_READ | QUERY_INFORMATION

PLAYER0   = 0x005e5f48   # physics player[0]
FRAMECNT  = 0x00659f00
STEP_ACC  = 0x005795d4
WIDTH     = 0x140        # bytes of the struct to show

class PROCESSENTRY32(C.Structure):
    _fields_ = [("dwSize", C.c_ulong), ("cntUsage", C.c_ulong), ("th32ProcessID", C.c_ulong),
                ("th32DefaultHeapID", C.POINTER(C.c_ulong)), ("th32ModuleID", C.c_ulong),
                ("cntThreads", C.c_ulong), ("th32ParentProcessID", C.c_ulong),
                ("pcPriClassBase", C.c_long), ("dwFlags", C.c_ulong), ("szExeFile", C.c_char * 260)]

def find_pid():
    names = (b"xg2_unpacked.exe", b"xg2pc.exe")
    snap = k.CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0)
    e = PROCESSENTRY32(); e.dwSize = C.sizeof(e)
    found = 0
    if k.Process32First(snap, C.byref(e)):
        while True:
            if e.szExeFile.lower() in names:
                found = e.th32ProcessID; break
            if not k.Process32Next(snap, C.byref(e)):
                break
    k.CloseHandle(snap)
    return found

class Mem:
    def __init__(self):
        self.pid = 0; self.h = None
    def ensure(self):
        if self.h and self.pid and find_pid() == self.pid:
            return True
        if self.h:
            k.CloseHandle(self.h); self.h = None
        self.pid = find_pid()
        if self.pid:
            self.h = k.OpenProcess(PROC, False, self.pid)
        return bool(self.h)
    def rd(self, addr, n):
        buf = (C.c_char * n)(); cnt = C.c_size_t()
        if k.ReadProcessMemory(self.h, C.c_void_p(addr), buf, n, C.byref(cnt)) and cnt.value == n:
            return bytes(buf)
        return None

mem = Mem()

# ---- GUI -------------------------------------------------------------------
root = tk.Tk()
root.title("XG2 Live Physics")
root.configure(bg="#101418")
root.attributes("-topmost", True)
mono = tkfont.Font(family="Consolas", size=10)
big = tkfont.Font(family="Consolas", size=14, weight="bold")

hdr = tk.Label(root, text="connecting...", font=big, fg="#7fff9f", bg="#101418", justify="left")
hdr.grid(row=0, column=0, columnspan=8, sticky="w", padx=6, pady=4)

# grid of field cells
COLS = 4
cells = []
nfields = WIDTH // 4
for i in range(nfields):
    r = 1 + i // COLS
    c = i % COLS
    lbl = tk.Label(root, text=f"+{i*4:03x}: ---", font=mono, fg="#5a6470", bg="#101418",
                   anchor="w", width=22)
    lbl.grid(row=r, column=c, sticky="w", padx=3, pady=0)
    cells.append(lbl)

prev = [None] * nfields
prev_pos = [0.0, 0.0, 0.0]
hot = [0] * nfields   # frames-since-changed counter for fade

def fmt(v):
    if abs(v) > 1e9 or v != v:
        return "----"
    return f"{v:+.2f}"

def tick():
    if not mem.ensure():
        hdr.config(text="waiting for game (xg2_unpacked.exe)...")
        root.after(200, tick)
        return
    d = mem.rd(PLAYER0, WIDTH)
    fc = mem.rd(FRAMECNT, 4)
    ac = mem.rd(STEP_ACC, 4)
    if d is None:
        hdr.config(text=f"pid {mem.pid}: read failed")
        root.after(100, tick)
        return
    x, y, z = struct.unpack_from('<fff', d, 0)
    dx, dy, dz = x-prev_pos[0], y-prev_pos[1], z-prev_pos[2]
    spd = (dx*dx+dy*dy+dz*dz) ** 0.5 * 30.0   # ~30 Hz sim
    prev_pos[0], prev_pos[1], prev_pos[2] = x, y, z
    frame = struct.unpack_from('<I', fc, 0)[0] if fc else 0
    acc = struct.unpack_from('<f', ac, 0)[0] if ac else 0.0
    hdr.config(text=f"pid {mem.pid}   frame {frame}   acc {acc:.3f}\n"
                    f"POS {x:10.1f} {y:10.1f} {z:10.1f}\n"
                    f"SPD {spd:10.1f} u/s")
    for i in range(nfields):
        v = struct.unpack_from('<f', d, i*4)[0]
        changed = (prev[i] is not None and abs(v - prev[i]) > 1e-4)
        prev[i] = v
        if changed:
            hot[i] = 12
        elif hot[i] > 0:
            hot[i] -= 1
        # color: bright green if actively changing, dim if static
        if hot[i] > 6:
            fg = "#ffe000"   # hot yellow = changing now
        elif hot[i] > 0:
            fg = "#7fff9f"   # green = changed recently
        else:
            fg = "#5a6470"   # gray = static
        cells[i].config(text=f"+{i*4:03x}:{fmt(v):>9}", fg=fg)
    root.after(33, tick)

tick()
root.mainloop()
