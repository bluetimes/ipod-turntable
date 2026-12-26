// Opening animation preview: sleeve -> pull -> land -> clean (while loading) -> needle drop.
// 25 fps. LOAD = simulated loading time in frames (real one comes from the decoder).
"use strict";
const fs = require("fs"), path = require("path");
const S = require("./scene.js");
const { P, N, HOME, SL, TAU, ARM_REST, ARM_PLAY, BRUSH_ANG, frame } = S;

const FPS = 25, LOAD = +(process.env.LOAD || 60);
const E = P.ease, seg = (f, a, b) => P.clamp((f - a) / (b - a));
const io = (u) => E.io(u), out3 = (u) => 1 - Math.pow(1 - u, 3), in2 = (u) => u * u;
const lerp = P.lerp;

// record spin: 33 1/3 rpm = 0.5556 rev/s
const REV_PER_F = (100 / 3 / 60) / FPS;

// ---------- timeline (frame numbers) ----------
const T = {};
T.sleeveIn = [0, 22];          // 1. sleeve slides in and settles
T.peek = [26, 32];             // 2. record peeks out...
T.stick = [32, 37];            //    ...catches for a beat...
T.slide = [37, 52];            //    ...and slides out
T.sleeveOut = [44, 58];        //    sleeve leaves
T.land = [52, 62];             // 3. lands with a small bounce, starts turning
T.brushIn = [62, 70];          // 4. brush in, cleaning while loading
T.clean = [70, 70 + Math.max(LOAD, Math.ceil(1 / REV_PER_F))];   // at least one full turn
T.brushOut = [T.clean[1], T.clean[1] + 8];
T.glint = [T.brushOut[0] + 2, T.brushOut[0] + 12];
T.armLift = [T.glint[1], T.glint[1] + 8];          // 5. arm lifts...
T.armSwing = [T.armLift[1], T.armLift[1] + 22];    //    ...swings over...
T.armDown = [T.armSwing[1], T.armSwing[1] + 16];   //    ...and lowers slowly
T.touch = T.armDown[1];                             //    contact: song starts here
T.end = T.touch + 30;

const SLEEVE_HOME = { x: 54, y: 7 };
const IN_SLEEVE = { x: SLEEVE_HOME.x + SL / 2, y: SLEEVE_HOME.y + SL / 2 };

function at(f) {
  const o = { arm: { ang: ARM_REST, lift: 0 }, dim: 0.35 };
  // sleeve
  if (f < T.sleeveOut[1]) {
    const uIn = out3(seg(f, ...T.sleeveIn));
    const uOut = in2(seg(f, ...T.sleeveOut));
    o.sleeve = { x: Math.round(lerp(180, SLEEVE_HOME.x, uIn) + uOut * 120), y: Math.round(SLEEVE_HOME.y + (1 - uIn) * 4) };
  }
  // record position
  let rx = IN_SLEEVE.x, ry = IN_SLEEVE.y, lift = 1;
  if (o.sleeve && f < T.peek[0]) { rx = o.sleeve.x + SL / 2; ry = o.sleeve.y + SL / 2; }
  const peek = out3(seg(f, ...T.peek)) * 13;
  const jit = f >= T.stick[0] && f < T.stick[1] && (f - T.stick[0]) % 2 === 1 ? 1 : 0;  // catches on the paper
  const slide = io(seg(f, ...T.slide));
  if (f >= T.peek[0]) { rx = IN_SLEEVE.x - peek - jit; ry = IN_SLEEVE.y; }
  if (f >= T.slide[0]) { rx = lerp(IN_SLEEVE.x - 13, HOME.x, slide); ry = lerp(IN_SLEEVE.y, HOME.y, slide); }
  // landing: shadow comes in, one small bounce
  if (f >= T.land[0]) {
    const u = seg(f, ...T.land);
    lift = u < 0.5 ? 1 - out3(u * 2) : u < 0.75 ? 0.25 : 0;
    ry = HOME.y - (u > 0.5 && u < 0.75 ? 1 : 0);
    rx = HOME.x;
  }
  // spin: starts on landing, eases up to 33 rpm
  let spin = 0;
  for (let k = T.land[0]; k < f; k++) spin += REV_PER_F * TAU * io(seg(k, T.land[0], T.land[0] + 25));
  // cleaning: a speck goes when it has passed under the brush AND the load has reached it
  const cleanF = f - T.clean[0];
  const progress = P.clamp(cleanF / LOAD);
  const turned = (s) => {          // has this speck passed under the brush since cleaning began?
    if (cleanF <= 0) return false;
    const a0 = (s.a + spinAt(T.clean[0])) % TAU, aNow = s.a + spin;
    const need = ((BRUSH_ANG - a0) % TAU + TAU) % TAU;
    return aNow - (s.a + spinAt(T.clean[0])) >= need;
  };
  const dust = f < T.brushOut[0] ? (s) => turned(s) && s.rank <= progress : (s) => true;
  // whole pixels: the device moves the record and the sleeve in whole pixels
  rx = HOME.x + Math.round(rx - HOME.x); ry = HOME.y + Math.round(ry - HOME.y);
  o.rec = { x: rx, y: ry, lift, a: spin, dust };
  if (f >= T.brushIn[0] && f < T.brushOut[1]) {
    o.brush = 1 - out3(seg(f, ...T.brushIn)) + in2(seg(f, ...T.brushOut));
  }
  if (f >= T.glint[0] && f < T.glint[1]) o.rec.shine = -2.36 + io(seg(f, ...T.glint)) * TAU;
  // arm: lift, swing, lower; tiny tremor on contact
  if (f >= T.armLift[0]) {
    const l = io(seg(f, ...T.armLift)), sw = io(seg(f, ...T.armSwing)), dn = seg(f, ...T.armDown);
    o.arm.lift = l * (1 - (1 - Math.pow(1 - dn, 2)));
    o.arm.ang = lerp(ARM_REST, ARM_PLAY, sw);
    if (f === T.touch || f === T.touch + 2) o.arm.ang += 0.004;
  }
  // light comes up at the needle drop: the one gesture
  if (f >= T.touch) o.dim = 0.35 * (1 - out3(seg(f, T.touch, T.touch + 6)));
  return o;
}
const spinCache = new Map();
function spinAt(f) {
  if (spinCache.has(f)) return spinCache.get(f);
  let s = 0;
  for (let k = T.land[0]; k < f; k++) s += REV_PER_F * TAU * io(seg(k, T.land[0], T.land[0] + 25));
  spinCache.set(f, s);
  return s;
}

if (require.main === module) {
const frames = [];
for (let f = 0; f < T.end; f++) frames.push(frame(at(f)));
console.log("frames", frames.length, "=", (frames.length / FPS).toFixed(1), "s; touch at", (T.touch / FPS).toFixed(2), "s");

// GIF: 2x for the phone; hold the last frame
const delays = frames.map((_, i) => (i === frames.length - 1 ? 1500 : 1000 / FPS));
fs.writeFileSync(path.join(__dirname, "intro.gif"), P.gif(frames, { delay: delays, scale: 2 }));
// key-frame sheet for checking
const keys = [0, 12, 22, 29, 34, 40, 46, 52, 56, 60, 66, T.clean[0] + 10, T.clean[0] + 30, T.brushOut[0] + 4, T.glint[0] + 5,
  T.armLift[1], T.armSwing[0] + 11, T.armDown[0] + 8, T.touch, T.touch + 6];
P.save(P.sheet(keys.map((k) => ({ buf: frames[k], label: String(k) })), { cols: 5, scale: 2 }), path.join(__dirname, "intro_keys.png"));
console.log("gif KB", (fs.statSync(path.join(__dirname, "intro.gif")).size / 1024).toFixed(0));
}
module.exports = { at, T, FPS, spinAt, LOAD, REV_PER_F };
