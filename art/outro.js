// Exit animation (MENU): needle lifts, arm goes home, record winds down,
// lifts off and slides back into the sleeve, which leaves. Mirror of intro.js.
"use strict";
const fs = require("fs"), path = require("path");
const S = require("./scene.js");
const { P, HOME, SL, TAU, ARM_REST, ARM_PLAY, frame } = S;

const FPS = 25;
const E = P.ease, seg = (f, a, b) => P.clamp((f - a) / (b - a));
const io = (u) => E.io(u), out3 = (u) => 1 - Math.pow(1 - u, 3), in2 = (u) => u * u;
const lerp = P.lerp;
const REV_PER_F = (100 / 3 / 60) / FPS;

const T = {};
T.lift = [0, 6];          // needle up: the light drops with it (the one gesture, reversed)
T.swing = [6, 24];        // arm back to the rest
T.lower = [24, 30];       // arm settles on the rest
T.spinDown = [0, 40];     // record winds down
T.sleeveIn = [34, 50];    // sleeve comes back from the right
T.rise = [42, 48];        // record lifts off the platter
T.slide = [48, 64];       // slides in
T.settle = [64, 70];      // last bit pushed home
T.sleeveOut = [76, 96];   // sleeve leaves; empty platter stays
T.end = 110;

const SLEEVE_HOME = { x: 54, y: 7 };
const IN_SLEEVE = { x: SLEEVE_HOME.x + SL / 2, y: SLEEVE_HOME.y + SL / 2 };

const spinAt = (() => {
  const c = [0];
  for (let k = 1; k <= T.end; k++) c.push(c[k - 1] + REV_PER_F * TAU * (1 - io(seg(k - 1, ...T.spinDown))));
  return (f) => c[f];
})();

function at(f) {
  const o = {};
  const l = io(seg(f, ...T.lift)), sw = io(seg(f, ...T.swing)), dn = io(seg(f, ...T.lower));
  o.arm = { ang: lerp(ARM_PLAY, ARM_REST, sw), lift: l * (1 - dn) };
  o.dim = 0.35 * out3(seg(f, ...T.lift));
  // sleeve
  if (f >= T.sleeveIn[0]) {
    const uIn = out3(seg(f, ...T.sleeveIn)), uOut = in2(seg(f, ...T.sleeveOut));
    o.sleeve = { x: Math.round(lerp(180, SLEEVE_HOME.x, uIn) + uOut * 120), y: Math.round(SLEEVE_HOME.y + (1 - uIn) * 4) };
  }
  // record
  if (f < T.settle[1]) {
    const lift = f < T.rise[0] ? 0 : out3(seg(f, ...T.rise));
    const s = io(seg(f, ...T.slide)), st = out3(seg(f, ...T.settle));
    const nearX = IN_SLEEVE.x - 13;
    let rx = lerp(HOME.x, nearX, s) + st * 13, ry = lerp(HOME.y, IN_SLEEVE.y, s);
  // whole pixels: the device moves the record and the sleeve in whole pixels
    rx = HOME.x + Math.round(rx - HOME.x); ry = HOME.y + Math.round(ry - HOME.y);
    o.rec = { x: rx, y: ry, lift, a: spinAt(f) };
  } else if (o.sleeve) {
    o.rec = { x: o.sleeve.x + SL / 2, y: o.sleeve.y + SL / 2, lift: 1, a: spinAt(f) };
  }
  return o;
}

if (require.main === module) {
const frames = [];
for (let f = 0; f < T.end; f++) frames.push(frame(at(f)));
console.log("frames", frames.length, "=", (frames.length / FPS).toFixed(1), "s");
const delays = frames.map((_, i) => (i === frames.length - 1 ? 1500 : 1000 / FPS));
fs.writeFileSync(path.join(__dirname, "outro.gif"), P.gif(frames, { delay: delays, scale: 2 }));
const keys = [0, 4, 10, 18, 26, 36, 44, 50, 56, 62, 68, 74, 84, 92, 109];
P.save(P.sheet(keys.map((k) => ({ buf: frames[k], label: String(k) })), { cols: 5, scale: 2 }), path.join(__dirname, "outro_keys.png"));
}
module.exports = { at, T, FPS, spinAt };
