// PLAY = 33 <-> 45 switch. The knob snaps over (with a tiny settle), the red tick moves,
// and the record winds up / down the way a real motor does (~0.5 s). Audio follows the
// same curve on the device: speed target 1.35 (45 / 33.33).
"use strict";
const fs = require("fs"), path = require("path");
const S = require("./scene.js");
const { P, HOME, TAU, ARM_PLAY, frame } = S;

const FPS = 25, RATIO = 45 / (100 / 3);           // audio ratio on the device
const VIS = 2;                                       // label turns 2x: 1.35 is too small to see on a 36px label
const REV33 = (100 / 3 / 60) / FPS;
const seg = (f, a, b) => P.clamp((f - a) / (b - a));
const io = (u) => P.ease.io(u);
// knob: 4 frames to cross, 1 frame overshoot, settle
const knobCurve = (u) => (u < 0.7 ? io(u / 0.7) * 1.08 : 1.08 - 0.08 * io((u - 0.7) / 0.3));

const presses = [{ at: 25, to: 1 }, { at: 85, to: 0 }];
const END = 135;
const frames = [];
let spin = 0;
for (let f = 0; f < END; f++) {
  let knob = 0, rate = 1;
  for (const p of presses) {
    if (f < p.at) continue;
    const from = 1 - p.to, k = knobCurve(seg(f, p.at, p.at + 6));
    knob = from + (p.to - from) * k;
    const m = io(seg(f, p.at + 2, p.at + 20));                 // motor lags the knob a little
    rate = (from ? VIS : 1) + ((p.to ? VIS : 1) - (from ? VIS : 1)) * m;
  }
  frames.push(frame({ rec: { x: HOME.x, y: HOME.y, a: spin }, arm: { ang: ARM_PLAY, lift: 0 }, knob }));
  spin += REV33 * rate * TAU;
}
fs.writeFileSync(path.join(__dirname, "speed.gif"), P.gif(frames, { delay: 1000 / FPS, scale: 2 }));
// sheet: knob close-ups around the first press, plus two full frames
const zoom = (b) => P.crop(b, 140, 100, 32, 28).scaled ? P.crop(b, 140, 100, 32, 28) : b;
const ks = [24, 25, 26, 27, 28, 29, 31, 40];
P.save(P.sheet([
  ...ks.map((k) => ({ buf: zoom(frames[k]), label: String(k), scale: 6 })),
  { buf: frames[20], label: "33", scale: 2 }, { buf: frames[60], label: "45", scale: 2 },
], { cols: 4 }), path.join(__dirname, "speed_keys.png"));
console.log("deg/frame 33:", (REV33*360).toFixed(1), "45:", (REV33*VIS*360).toFixed(1));
console.log("frames", frames.length, "ratio", RATIO.toFixed(3));
