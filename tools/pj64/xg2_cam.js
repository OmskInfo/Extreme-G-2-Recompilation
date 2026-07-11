// XG2 CAMERA / SURFACE oracle for Project64 Dev 4.0 -- diff the REAL game against our port at the
// X-bridge EXIT, where our port's camera height (eyeY - bikeY) drops from a healthy ~150-190 down to
// as low as -105 (camera below the bike) while the ACTUAL 3D eye-target distance stays constant
// (~360-390) -- i.e. NOT a too-close-distance-clamp issue, and NOT a rail mismatch (our port's own
// native-recovery replica reports a clean match at every one of these dips). The remaining hypothesis:
// the chase offset is built from the bike's orientation basis vectors (0x80098A64-B80), so banking /
// track-crown tilt rotates a CONSTANT-LENGTH offset to point more horizontally and less vertically.
// This script logs the same d/dist3d metrics from real hardware so we can tell whether the ORIGINAL
// game does the exact same thing at this geometry (faithful, not a bug) or stays level (real bug).
//
// SETUP: Options > Settings > uncheck "Basic mode"; Advanced > check "Always use interpreter core"; Reset.
// Run this, then RACE Aquanar and drive across the X-bridge (both the entry crossover AND the exit,
// where the ribbon merges back) a couple times. Then send me %TEMP%\pj64_xg2_cam.log
//
// Fields (identical addresses to our port -- same game):
//   bike 0x80170880: pos +0/4/8, up-vector +0x40/44/48, surface-normal +0x298/29C/2A0
//   collision state +0x3B0: idx @+0x3B2, curTri @ +0x3B0 + idx*2 + 4
//   camera 0x80090EA0: eye +0, target +0xC/0x10/0x14, up +0x18
//   race phase 0x80181E48 (0 = racing)
var BIKE = 0x80170880, CAM = 0x80090EA0, PHASE = 0x80181E48;
var buf = "", frame = 0, ppx = 0, ppz = 0, have = false;

// Defensive readers: mem.getblock can hand back a short/empty buffer on some frames -> readFloatBE
// throws "invalid args". Guard on length and fall back to 0.
function f32(a) { var b = mem.getblock(a, 4); return (b && b.length >= 4) ? b.readFloatBE(0) : 0; }
function u32(a) { var b = mem.getblock(a, 4); return (b && b.length >= 4) ? (b.readUInt32BE(0) >>> 0) : 0; }
function u16(a) { var b = mem.getblock(a, 2); return (b && b.length >= 2) ? b.readUInt16BE(0) : 0; }
function s16(a) { var v = u16(a); return v >= 0x8000 ? v - 0x10000 : v; }
// Batch disk writes: rewriting the whole (growing) buffer every frame stalls the emulation thread and
// throws a core exception. Accumulate and flush only every 30 frames.
var wpending = 0;
function out(l) {
    buf += l + "\n";
    if (++wpending >= 30) { wpending = 0; fs.writefile("C:/Users/pi/AppData/Local/Temp/pj64_xg2_cam.log", buf); }
}

var sampleN = 0;
events.onsptask(function () {
  try {
    if (u32(PHASE) !== 0) return;   // racing only
    frame++;
    var px = f32(BIKE), py = f32(BIKE + 4), pz = f32(BIKE + 8);
    var sx = f32(BIKE + 0x298), sy = f32(BIKE + 0x29C), sz = f32(BIKE + 0x2A0);
    var mag = Math.sqrt(sx * sx + sy * sy + sz * sz);
    var idx = u16(BIKE + 0x3B2);
    var curTri = s16(BIKE + 0x3B0 + idx * 2 + 4);
    var mark = mag > 1.0 ? "  <<< surf.mag " + mag.toFixed(2) + " (>1.0!)" : "";
    var jump = have ? Math.sqrt((px - ppx) * (px - ppx) + (pz - ppz) * (pz - ppz)) : 0;
    // Rail-mismatch detection inputs (game code @0x80098E58): collision states of the BIKE (0x80170C30)
    // and the CAMERA's eye probe (0x80090FEC = cam+0x14C): idx @+2, curTri pair @+4/+6, rail-id pair
    // @+0x84/+0x86. On real HW the camera-recovery (copy bike state -> cam state) fires off these.
    var bcs = 0x80170C30, ccs = 0x80090FEC;
    function csdump(b) {
        return "[i=" + s16(b + 2) + " t=" + s16(b + 4) + "/" + s16(b + 6) +
               " r=" + s16(b + 0x84) + "/" + s16(b + 0x86) + "]";
    }
    var eyeX = f32(CAM), eyeY = f32(CAM + 4), eyeZ = f32(CAM + 8);
    var tgtX = f32(CAM + 0xC), tgtY = f32(CAM + 0x10), tgtZ = f32(CAM + 0x14);
    var d = eyeY - py;   // eyeY - bikeY, matches our port's [eye-scan] metric
    var dist3d = Math.sqrt((eyeX - tgtX) * (eyeX - tgtX) + (eyeY - tgtY) * (eyeY - tgtY) + (eyeZ - tgtZ) * (eyeZ - tgtZ));
    // Only write on: a low margin (the dip we're hunting), or a 1-in-30 baseline sample -- keeps the
    // file a manageable size over a multi-minute real-hardware drive instead of every single frame.
    sampleN++;
    if (d < 100 || (sampleN % 30) === 0) {
        out("f" + frame +
            " pos=(" + px.toFixed(0) + "," + py.toFixed(0) + "," + pz.toFixed(0) + ")" +
            " up=(" + f32(BIKE + 0x40).toFixed(2) + "," + f32(BIKE + 0x44).toFixed(2) + "," + f32(BIKE + 0x48).toFixed(2) + ")" +
            " surf=(" + sx.toFixed(2) + "," + sy.toFixed(2) + "," + sz.toFixed(2) + ") mag=" + mag.toFixed(2) +
            " camEye=(" + eyeX.toFixed(0) + "," + eyeY.toFixed(0) + "," + eyeZ.toFixed(0) + ")" +
            " camTgt=(" + tgtX.toFixed(0) + "," + tgtY.toFixed(0) + "," + tgtZ.toFixed(0) + ")" +
            " d=" + d.toFixed(1) + " dist3d=" + dist3d.toFixed(1) +
            " curTri=" + curTri + " jump=" + jump.toFixed(0) +
            " bikeCS" + csdump(bcs) + " camCS" + csdump(ccs) + mark);
    }
    ppx = px; ppz = pz; have = true;
  } catch (e) { /* skip a bad frame rather than spam the console */ }
});

script.keepalive(true);
console.log("XG2 camera/surface oracle ARMED (needs Interpreter core). Race Aquanar, cross the X-bridge (esp. the EXIT) -> pj64_xg2_cam.log");
console.log("Logs on d<100 (low camera margin) or every 30th frame otherwise. Watch for d dropping while dist3d stays ~360-390.");
