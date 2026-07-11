// XG2 COLLISION-WALK trace for Project64 Dev 4.0  -- the decisive 1:1 diff for the black-race bug.
// Our recomp's racer collision walk fails to find the bike's triangle (it linear-scans every triangle
// and never stops -> degenerate -> NaN -> black race). This captures the REAL game's racer collision on
// the SAME track so we can compare, arg-for-arg and hop-for-hop, and see where ours goes wrong.
//
// SETUP: Options > Settings > uncheck "Basic mode"; Advanced > check "Always use interpreter core"; Reset.
// Then run this script and RACE the FIRST Extreme Contest race (Aquanor Harbour) -- the one our port loads.
// Sit at the start line a couple seconds, then drive a little. Then send me pj64_xg2_walk.log.
//
// RACER collision-state object = 0x80170c30 (a0 of func_800F1604 for the player).
var RACER_CS = 0x80170c30;
var F1604 = 0x800F1604;   // COLL_QUERY (the track-surface walk)
var F02A4 = 0x800F02A4;   // per-hop adjacency/triangle step (called once per triangle the walk visits)
var F0600 = 0x800F0600;   // coll_SURFACE (fires only when the walk SUCCEEDS)

var buf = "";
var inRacer = false;      // true while inside the racer's func_800F1604
var hops = 0;             // hops in the current racer query
var qn = 0;               // racer query counter
var QCAP = 20;            // only log the first N racer queries (the first race frames)
var HOPCAP = 90;          // cap hops per query so a runaway scan doesn't flood

function f32(addr) { return mem.getblock(addr, 4).readFloatBE(0); }
function u32(name) { return cpu.gpr[name] >>> 0; }
function pt(addr) {
    var b = mem.getblock(addr, 12);
    return "(" + b.readFloatBE(0).toFixed(1) + "," + b.readFloatBE(4).toFixed(1) + "," + b.readFloatBE(8).toFixed(1) + ")";
}
function out(line) { console.log(line); buf += line + "\n"; fs.writefile("C:/Users/pi/AppData/Local/Temp/pj64_xg2_walk.log", buf); }

// One-shot dump of the mesh table so we can compare it against our port's (which looks broken: most
// triangles have back-link(+0x18)==self, and all normals are pure vertical). Per-tri (stride 0x38):
// vtx int @+0/4/8, normal shorts @+0xC/+0xE/+0x10, field @+0x16, back-link @+0x18.
// meshBase is grabbed straight from the walk (func_800F02A4's a0) so we don't depend on the ptr chain.
var meshBase = 0;
function dumpMesh() {
    if (!meshBase) { out("[mesh] no base captured yet"); return; }
    out("[mesh] base=0x" + meshBase.toString(16) + "  (vtx@+0/4/8, normal@+0xC/E/10, f16@+0x16, backlink@+0x18)");
    for (var t = 0; t < 30; t++) {
        var r = mem.getblock(meshBase + t * 0x38, 0x38);
        out("[mesh] tri" + t +
            " vtx=(" + r.readInt32BE(0) + "," + r.readInt32BE(4) + "," + r.readInt32BE(8) + ")" +
            " nrm=(" + r.readInt16BE(0xC) + "," + r.readInt16BE(0xE) + "," + r.readInt16BE(0x10) + ")" +
            " f16=0x" + (r.readUInt16BE(0x16) & 0xFFFF).toString(16) +
            " link18=" + r.readInt16BE(0x18));
    }
}
var meshDumped = false;

// func_800F1604 entry: is this the racer? If so, log the query args (point / dir / a3-as-float) and arm hop logging.
events.onexec(F1604, function () {
    var a0 = u32("a0");
    inRacer = (a0 === RACER_CS);
    if (!inRacer) return;
    if (qn >= QCAP) { inRacer = false; return; }
    qn++; hops = 0;
    if (qn === 2 && !meshDumped) { meshDumped = true; dumpMesh(); }
    // a3 is the 4th GPR arg; may be a float bit-pattern -- show both int and float views.
    var a3 = u32("a3");
    var a3buf = new Buffer(4); a3buf.writeUInt32BE(a3, 0); var a3f = a3buf.readFloatBE(0);
    out("[Q" + qn + "] func_800F1604 a1=0x" + u32("a1").toString(16) + " pt=" + pt(u32("a1")) +
        " | a2=0x" + u32("a2").toString(16) + " vec=" + pt(u32("a2")) +
        " | a3=0x" + a3.toString(16) + " (" + a3f.toFixed(2) + ")");
});

// func_800F02A4: one call per triangle the walk visits. Log the triangle index (a1) while in the racer query.
events.onexec(F02A4, function () {
    if (!meshBase) { meshBase = cpu.gpr.a0 >>> 0; }   // a0 = mesh base; grab it for dumpMesh()
    if (!inRacer) return;
    if (hops >= HOPCAP) return;
    hops++;
    var tri = cpu.gpr.a1 << 16 >> 16;   // sign-extend low 16 bits
    out("[Q" + qn + "]   hop " + hops + " tri=" + tri);
});

// func_800F0600: the walk SUCCEEDED and is computing the surface. Mark it (this is what our walk never reaches).
events.onexec(F0600, function () {
    if (!inRacer) return;
    out("[Q" + qn + "]   >>> coll_SURFACE reached after " + hops + " hops (WALK SUCCEEDED)");
    inRacer = false;   // done with this query
});

script.keepalive(true);
console.log("XG2 collision-walk trace ARMED (needs Interpreter core). Race the FIRST Extreme Contest track; logs racer query args + walk hops -> pj64_xg2_walk.log");
