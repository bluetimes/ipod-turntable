// Song change (forward / back): needle lifts in place, the record slides off,
// the next one slides in from the other side, lands, needle drops. Short (~1.4 s)
// because it is pressed often; the light dips a little while the needle is up.
"use strict";
const fs = require("fs"), path = require("path");
const S = require("./scene.js");
const { P, HOME, TAU, ARM_PLAY, LABELS, frame } = S;

const FPS = 25;
const seg = (f, a, b) => P.clamp((f - a) / (b - a));
const io = (u) => P.ease.io(u), out3 = (u) => 1 - Math.pow(1 - u, 3), in2 = (u) => u * u;
const REV_PER_F = (100 / 3 / 60) / FPS;

const C = { lift: [0, 5], out: [4, 14], in: [12, 26], land: [26, 29], drop: [29, 37], len: 37 };
const OFF = 128;   // far enough that the record (r 57) is gone

// one change; dir +1 = forward (old leaves left, new comes from right)
function change(f, dir, fromL, toL, spin0) {
  const l = io(seg(f, ...C.lift)), d = io(seg(f, ...C.drop));
  const arm = { ang: ARM_PLAY, lift: l * (1 - d) };
  const dim = 0.12 * l * (1 - d);
  const spin = spin0 + f * REV_PER_F * TAU;
  let rec;
  if (f < C.in[0] + 4 && seg(f, ...C.out) < 1) {
    const u = in2(seg(f, ...C.out));
    rec = { x: HOME.x - dir * Math.round(u * OFF), y: HOME.y, lift: l, a: spin, label: fromL };
  }
  if (f >= C.in[0]) {
    const u = out3(seg(f, ...C.in));
    const landing = seg(f, ...C.land);
    const r2 = { x: HOME.x + dir * Math.round((1 - u) * OFF), y: HOME.y, lift: f < C.land[0] ? 1 : 1 - landing, a: spin, label: toL };
    if (!rec || seg(f, ...C.out) >= 1) rec = r2;
    else rec = [rec, r2];
  }
  return { rec, arm, dim };
}

module.exports = { change, C, OFF, REV_PER_F, FPS };
if (require.main === module) {
// timeline for the preview: play, fwd, play, fwd, play, back, play
const playF = 20, frames = [];
let spin = 0, label = 0;
const playing = (n) => { for (let i = 0; i < n; i++) { frames.push(frame({ rec: { x: HOME.x, y: HOME.y, a: spin, label: LABELS[label] }, arm: { ang: ARM_PLAY, lift: 0 } })); spin += REV_PER_F * TAU; } };
const doChange = (dir) => {
  const to = (label + dir + LABELS.length) % LABELS.length;
  for (let f = 0; f < C.len; f++) {
    const o = change(f, dir, LABELS[label], LABELS[to], spin);
    frames.push(frame(Array.isArray(o.rec) ? { ...o, rec: o.rec[1], rec2: o.rec[0] } : o));  // both on screen: leaving one under
  }
  spin += C.len * REV_PER_F * TAU;
  label = to;
};

playing(playF); doChange(+1); playing(playF); doChange(+1); playing(playF); doChange(-1); playing(playF);
console.log("frames", frames.length, (frames.length / FPS).toFixed(1) + "s; one change", (C.len / FPS).toFixed(2) + "s");
fs.writeFileSync(path.join(__dirname, "change.gif"), P.gif(frames, { delay: 1000 / FPS, scale: 2 }));
const base = playF;
const keys = [0, 3, 6, 9, 12, 15, 18, 21, 24, 27, 30, 33, 36].map((k) => base + k);
P.save(P.sheet(keys.map((k) => ({ buf: frames[k], label: String(k - base) })), { cols: 5, scale: 2 }), path.join(__dirname, "change_keys.png"));
}
