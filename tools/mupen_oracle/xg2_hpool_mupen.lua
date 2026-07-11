-- XG2 HPOOL+OVERLAY 1:1 DUMP for mupen64plus Lua console
-- Port of the XG2_HPOOL_DUMP hook from our recomp (app/main.cpp xg2_dbg_b1558)
-- and of xg2_hpool.js (PJ64). Dumps the same fields so the recomp log can be
-- diffed 1:1 against both references.
--
-- Install: place in mupen64plus install dir under "lua/" and enable via
-- mupen64plus-ui-console with --lua or by setting LuaConsoleLuaScript in the
-- config. Run XG2 to the same point as our recomp (Extreme Contest, ~30s race).
--
-- mupen64plus Lua API used: emu.framecount(), memory.readfloat, memory.readint,
-- emu.print, emu.printverbose (or just print). The Lua console calls the
-- registered callbacks each frame.

local DUMP_EVERY_N_FRAMES = 60  -- ~0.5/sec at 60fps (mupen64plus may run at 60)

-- mupen64plus RDRAM is laid out as one flat buffer; the N64 vaddr maps to
-- RDRAM offset directly when masked with 0x7FFFFF (8MB), and the bytes are
-- in MEMORY ORDER (no ^3 swap -- mupen64plus's memory API handles endianness).
-- Our recomp uses MEM_W which byte-swaps on read (rdram[addr ^ 3]); here the
-- Lua API does the same conceptually (returns host-order uint32 from N64 big-
-- endian memory), so a uint32 read at N64 vaddr 0x801823DC returns the same
-- value both ways.

local function rd32(addr)
    -- N64 vaddr to RDRAM offset (KSEG0 direct map, mask low 8MB)
    local off = addr & 0x7FFFFF
    if off < 0 then return 0 end
    -- memory.read_dword / readuint / readint depending on the mupen64plus API
    -- variant. mupen64plus.lua's standard is memory.readfloat (returns lua number).
    -- We need raw uint32 (no endian conversion), so use memory.readbyte and pack.
    -- (mupen64plus.lua standard: memory.readfloat returns a host-endian float read
    -- from a big-endian 4-byte N64 location, so we use that for floats and pack
    -- bytes for uint32.)
    local b0 = memory.readbyte(off + 0)
    local b1 = memory.readbyte(off + 1)
    local b2 = memory.readbyte(off + 2)
    local b3 = memory.readbyte(off + 3)
    return (b0 << 24) | (b1 << 16) | (b2 << 8) | b3
end

local function rd_float(addr)
    local u = rd32(addr)
    -- N64 float (big-endian 4 bytes) -> host float. Use mupen64plus's readfloat.
    local off = addr & 0x7FFFFF
    return memory.readfloat(off)  -- returns host float read from BE N64 location
end

-- print a single hex line in the same format as our recomp's [hpool-dump]
local function pad(s, n) while #s < n do s = " " .. s end; return s end
local function hx(u) return string.format("0x%08X", u & 0xFFFFFFFF) end

local frame = 0
local printed = 0
local MAX_DUMPS = 20

local function dump_hpool(reason)
    if printed >= MAX_DUMPS then return end
    printed = printed + 1
    local bike = 0x80170880

    local pool = rd32(0x801823DC)
    local sz   = rd32(0x801823E0)
    local frh  = rd32(0x801823D4)
    local tbl  = rd32(0x801823D0)

    print(string.format("[hpool-dump] f=%d %s | POOL_HEAD=0x%08X size=0x%X freeH=0x%08X tbl=0x%08X",
        frame, reason, pool, sz, frh, tbl))
    if pool >= 0x80000000 and pool < 0x80800000 then
        local p0 = rd32(pool)
        local p1 = rd32(pool + 4)
        local p2 = rd32(pool + 8)
        local p3 = rd32(pool + 12)
        print(string.format("  pool[0..3]=%s %s %s %s", hx(p0), hx(p1), hx(p2), hx(p3)))
    end

    -- physics overlay floats
    local OVF = {0x800E6F98,0x800E6F9C,0x800E6FA0,0x800E6F8C,0x800E6F90,0x800E6F94,
                 0x800E7134,0x800E7138,0x800E713C,0x800E7140,0x800E7144,0x800E7148,0x800E714C}
    print("  -- physics overlay floats (rodata) --")
    for _, a in ipairs(OVF) do
        local u = rd32(a)
        local f = rd_float(a)
        print(string.format("    0x%08X = 0x%08X (f=%g)", a, u, f))
    end

    local sd = rd32(0x800EC400); local s2 = rd32(0x800EC404)
    print(string.format("  -- stream-asset @0x800EC400: [0]=0x%08X [4]=0x%08X --", sd, s2))

    -- bike surface vector + coll state
    local sx = rd_float(bike + 0x298)
    local sy = rd_float(bike + 0x29C)
    local sz2 = rd_float(bike + 0x2A0)
    print(string.format("  -- bike+0x298 (SURFACE) = (f=%g, f=%g, f=%g) --", sx, sy, sz2))
    local cs = rd32(bike + 0x3B0)
    -- curTri is int16 at N64 +0x3B2 = upper 16 of the BE 32-bit word (the (cs >> 16) bits)
    local curTri = (cs >> 16) & 0xFFFF
    if curTri >= 0x8000 then curTri = curTri - 0x10000 end  -- sign-extend
    local cs4 = rd32(bike + 0x3B4)
    print(string.format("  -- bike+0x3B0..+0x3B7 = %s %s (curTri int16 = %d) --", hx(cs), hx(cs4), curTri))
end

-- One-shot dump at phase transitions
local lastPhase = -2
local function onFrame()
    frame = frame + 1
    if frame % DUMP_EVERY_N_FRAMES ~= 0 and printed < MAX_DUMPS then
        -- also dump on phase change
        local phase = rd32(0x80181E48) & 0xFFFFFFFF
        if phase ~= lastPhase then
            lastPhase = phase
            if phase == 0 and printed < 3 then
                dump_hpool(string.format("phase->0 entry (f=%d)", frame))
            end
        end
        return
    end
    dump_hpool(string.format("periodic (f=%d)", frame))
end

emu.registerframeadvance(onFrame)
print("XG2 hpool+overlay dump ARMED (mupen64plus lua console). Dumps every " .. DUMP_EVERY_N_FRAMES .. " frames + phase->0 entries.")
