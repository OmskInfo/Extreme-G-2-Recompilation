// XG2 HUD ORACLE v2 (Project64 Dev 4.0) -- which code actually draws the in-race HUD in mode 6?
// Port state at a HUD-less contest race MATCHES real hw (mode=6, objTbl[80168FAC]=0, rcnt=1,
// attract flags clear), so the difference is pure execution. Probe the candidate functions and
// log which ones run on real hardware during a race with a visible HUD.
//
// SETUP: Options > Settings > uncheck "Basic mode"; Advanced > check "Always use interpreter core";
// Reset. Run this, play into an Extreme Contest race, drive ~10s.
// Log: %TEMP%\pj64_xg2_hud2.log
var buf = "";
function out(l) { console.log(l); buf += l + "\n"; fs.writefile("C:/Users/pi/AppData/Local/Temp/pj64_xg2_hud2.log", buf); }
function u32(a) { var b = mem.getblock(a, 4); return (b && b.length >= 4) ? (b.readUInt32BE(0) >>> 0) : 0; }
function hx(v) { return "0x" + (v >>> 0).toString(16); }

var frame = 0;
function inRace() {
    return u32(0x80181E48) === 0 && u32(0x80173C28) >= 1 && (u32(0x80092B88) & 0x5000) === 0;
}

// Candidate functions; each logs its first few executions with race-state context.
var probes = [
    [0x8010A2BC, "HUDpass_10A2BC"],   // the pass our port guards off (walks objTbl)
    [0x8010AAC8, "HUDinit_10AAC8"],   // HUD object-table init (mode 0xE gate)
    [0x800BA608, "scrh_BA608"],       // overlay#2 screen handler (contest intro descriptor +0)
    [0x800D2F2C, "contest_disp"],     // contest dispatcher (D_800E64BC==2 -> dee78)
    [0x800D2E34, "contest_scr"],      // contest screen fn
    [0x800C9704, "menu_C9704"],       // menu dispatch
    [0x800C5AA0, "scrloop_C5AA0"],    // screen-system main loop (runs in race too?)
    [0x800DEE78, "dee78"],            // championship state machine
];
probes.forEach(function (p) {
    var addr = p[0], name = p[1], hits = 0, raceHits = 0;
    events.onexec(addr, function () {
        var r = inRace();
        if (r) raceHits++;
        if (hits < 4 || (r && raceHits <= 4)) {
            out("[exec] " + name + " ra=" + hx(cpu.gpr.ra) + " inRace=" + (r ? 1 : 0) +
                " objTbl=" + hx(u32(0x80168FAC)) + " f" + frame);
        }
        hits++;
    });
});

// who WRITES the HUD object table pointer (any path)?
var wr = 0;
events.onwrite(0x80168FAC, function () {
    if (wr++ < 8) out("[objtbl-write] pc=" + hx(cpu.pc) + " f" + frame);
});

var lastRace = -1;
events.onsptask(function () {
    frame++;
    var r = inRace() ? 1 : 0;
    if (r !== lastRace) { lastRace = r; out("f" + frame + " inRace=" + r + " mode=" + hx(u32(0x80184580)) + " objTbl=" + hx(u32(0x80168FAC))); }
});

script.keepalive(true);
console.log("XG2 HUD oracle v2 ARMED. Play into an Extreme Contest race, drive ~10s.");
