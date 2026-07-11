// XG2 HUD ORACLE for Project64 Dev 4.0 -- how does the REAL game build the racing HUD in mode 6?
//
// Our port: race-init only calls func_8010AAC8 (allocates the HUD object table -> [0x80168FAC])
// when game mode [0x80184580] == 0xE (single race). Extreme Contest races in mode 6, so the table
// stays NULL and our HUD render pass is skipped -> no HUD. Real hardware SHOWS a HUD in mode 6,
// so it must either reach func_8010AAC8 another way (function-pointer call) or populate/draw the
// HUD via a different path. This script answers that.
//
// SETUP: Options > Settings > uncheck "Basic mode"; Advanced > check "Always use interpreter core";
// Reset. Run this script, then play: menus -> EXTREME CONTEST -> race a lap. Send me
// %TEMP%\pj64_xg2_hud.log
var buf = "";
function out(l) { console.log(l); buf += l + "\n"; fs.writefile("C:/Users/pi/AppData/Local/Temp/pj64_xg2_hud.log", buf); }
function u32(a) { return mem.getblock(a, 4).readUInt32BE(0) >>> 0; }
function hx(v) { return "0x" + (v >>> 0).toString(16); }

var frame = 0, lastMode = -1, lastTbl = -1;

// 1) Does the HUD-table init EVER run (any call path, incl. function pointers)? Log caller (ra).
var initHits = 0;
events.onexec(0x8010AAC8, function () {
    if (initHits++ >= 8) return;
    out("[hudinit] func_8010AAC8 CALLED  ra=" + hx(cpu.gpr.ra) + "  mode=" + hx(u32(0x80184580)) + "  f" + frame);
});

// 2) Who writes the HUD object-table pointer [0x80168FAC]?
var wrHits = 0;
events.onwrite(0x80168FAC, function () {
    if (wrHits++ >= 8) return;
    out("[objtbl-write] pc=" + hx(cpu.pc) + "  f" + frame + "  (value visible next sample)");
});

// 3) Per-frame sample: mode + objTbl value; log on change.
events.onsptask(function () {
    frame++;
    var mode = u32(0x80184580);
    var tbl = u32(0x80168FAC);
    if (mode !== lastMode || tbl !== lastTbl || (frame % 240) === 0) {
        lastMode = mode; lastTbl = tbl;
        out("f" + frame + " mode=" + hx(mode) + " objTbl[80168FAC]=" + hx(tbl) +
            " romMode[80093338]=" + hx(u32(0x80093338)));
    }
});

script.keepalive(true);
console.log("XG2 HUD oracle ARMED (needs Interpreter core). Play into an Extreme Contest race, drive a lap -> pj64_xg2_hud.log");
