// Wooden turntable, full nano 2G screen (176x132), drawn in code with codixel.
// Focus: the record and the tonearm. Everything else quiet.
"use strict";
const path = require("path");
const SK = process.env.CODIXEL || require("path").join(__dirname, "lib", "codixel");
const P = require(SK + "/core/pixel.js");
const N = require(SK + "/ipod/ipod.js")(P, "nano2g");
const OUT = __dirname;

const W = 176, H = 132;
const unp = (c) => P.unpack(c);

// ---------- palettes (one light: top left) ----------
const WOOD = P.hueRamp(6, { hue: 24, shift: 22, sat: 0.55, satDrop: 0.3, light: [0.16, 0.56] }).map(unp);
const VINYL = [[8, 8, 12], [18, 18, 26], [30, 31, 42], [48, 50, 66], [82, 86, 106], [130, 134, 152]];
const RED = P.hueRamp(4, { hue: 356, shift: 16, sat: 0.72, satDrop: 0.2, light: [0.3, 0.55] }).map(unp);
const CREAM = [238, 226, 198];
const METAL = P.hueRamp(5, { hue: 40, shift: 30, sat: 0.22, satDrop: 0.4, light: [0.22, 0.86] }).map(unp);
const FRAME = [22, 16, 14];

// ---------- geometry ----------
const PL = { x0: 3, y0: 3, x1: 172, y1: 128, r: 5 };            // plinth (inclusive)
const REC = { x: 64.5, y: 66.5, r: 57 };                          // record
const LAB = 18;                                                   // label radius
const PIV = { x: 150, y: 30 };                                    // tonearm pivot
const NEEDLE = { x: 106, y: 95 };                                 // stylus on the record

const inRound = (x, y, b) => {
  if (x < b.x0 || x > b.x1 || y < b.y0 || y > b.y1) return false;
  const cx = x < b.x0 + b.r ? b.x0 + b.r : x > b.x1 - b.r ? b.x1 - b.r : x;
  const cy = y < b.y0 + b.r ? b.y0 + b.r : y > b.y1 - b.r ? b.y1 - b.r : y;
  return (x - cx) ** 2 + (y - cy) ** 2 <= b.r * b.r + 0.5;
};

function drawPlinth(buf) {
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
    if (!inRound(x, y, PL)) { buf.pset(x, y, FRAME); continue; }
    // bevel like the pixel buttons: light top/left lip, dark bottom/right lip, dark outline
    const edge = !inRound(x - 1, y, PL) || !inRound(x + 1, y, PL) || !inRound(x, y - 1, PL) || !inRound(x, y + 1, PL);
    if (edge) { buf.pset(x, y, WOOD[0]); continue; }
    const top = !inRound(x, y - 2, PL) || !inRound(x - 2, y, PL);
    const bot = !inRound(x, y + 3, PL) || !inRound(x + 2, y, PL);
    // horizontal grain: long stretched noise, a few plank seams
    const g = P.fbm(x * 0.018, y * 0.42, 3, 7);
    const streak = P.fbm(x * 0.05, y * 0.9, 2, 3);
    let v = 0.42 + (g - 0.5) * 0.9 + (streak - 0.5) * 0.25 - (y / H) * 0.12;
    if (top) v = 0.98;
    if (bot) v = Math.min(v, 0.12);
    let i = P.band(P.clamp(v), WOOD.length, x, y, 0.25);
    if ((y === 44 || y === 87) && !top && !bot) i = Math.max(0, i - 2);   // plank seams
    buf.pset(x, y, WOOD[i]);
  }
}

// dark shadow of the record and arm on the wood, offset away from the light
function drawShadow(buf, shapeFn) {
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
    if (!inRound(x, y, PL) || !shapeFn(x - 2, y - 2)) continue;
    const c = buf.get(x, y), i = WOOD.findIndex((w) => P.col(w) === c);
    if (i > 0) buf.pset(x, y, WOOD[Math.max(0, i - 2)]);
  }
}

function drawRecord(buf) {
  const { x: cx, y: cy, r: R } = REC;
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
    const dx = x + 0.5 - cx, dy = y + 0.5 - cy, r = Math.hypot(dx, dy);
    if (r > R || r <= LAB - 0.4) continue;
    const th = Math.atan2(dy, dx);
    // anisotropic sheen: bright wedges facing the light (top-left) and opposite
    const s = Math.pow(Math.abs(Math.cos(th - (-2.36))), 6);
    let i;
    if (r > R - 1) i = 0;                                         // outline
    else if (r > R - 3) {                                         // raised rim, lit top-left
      const lit = Math.cos(th + 2.36);
      i = lit > 0.3 ? 4 : lit > -0.3 ? 3 : 2;
    } else if (r < LAB + 3) i = 1;                                // run-out groove near label
    else {
      const gap = [27, 35, 43].some((g) => Math.abs(r - g) < 0.7); // track gaps
      const groove = Math.floor(r) % 2 === 0;
      const base = P.band(0.15 + s * 0.75, 5, x, y, 0.3);         // 0..4
      i = gap ? Math.max(0, base - 1) : groove ? Math.min(5, base + (s > 0.4 ? 1 : 0)) : base;
      i = Math.max(1, i);
    }
    buf.pset(x, y, VINYL[i]);
  }
}

// label, rotated by angle a (radians). Only this part spins.
function drawLabel(buf, a = 0) {
  const { x: cx, y: cy } = REC;
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
    const dx = x + 0.5 - cx, dy = y + 0.5 - cy, r = Math.hypot(dx, dy);
    if (r > LAB - 0.4) continue;
    let c;
    if (r > LAB - 1.5) c = RED[0];
    else {
      const lit = (-dx - dy) / (LAB * 1.41);                      // flat paper, faint light
      c = RED[P.band(0.62 + lit * 0.35, RED.length, x, y, 0.25)];
    }
    // rotating mark: a cream dash on one side, a dot on the other
    const ca = Math.cos(-a), sa = Math.sin(-a), u = dx * ca - dy * sa, v = dx * sa + dy * ca;
    if (Math.abs(v) < 1.3 && u > 6 && u < 13) c = CREAM;
    if (Math.hypot(u + 10, v) < 1.4) c = CREAM;
    if (Math.abs(r - 14) < 0.45) c = RED[0];                     // thin printed ring
    if (r < 2.2) c = METAL[3];                                    // spindle
    if (r < 1.1) c = METAL[4];
    buf.pset(x, y, c);
  }
}

// tonearm: base, counterweight, tube, headshell
const ARM = (() => {
  const dx = NEEDLE.x - PIV.x, dy = NEEDLE.y - PIV.y, L = Math.hypot(dx, dy);
  return { ux: dx / L, uy: dy / L, L };
})();
const onTube = (x, y) => {
  const px = x + 0.5 - PIV.x, py = y + 0.5 - PIV.y;
  const t = px * ARM.ux + py * ARM.uy, d = px * -ARM.uy + py * ARM.ux;
  return t > 4 && t < ARM.L - 8 && Math.abs(d) < 1.3 ? { t, d } : null;
};
const onHead = (x, y) => {
  const px = x + 0.5 - PIV.x, py = y + 0.5 - PIV.y;
  const t = px * ARM.ux + py * ARM.uy, d = px * -ARM.uy + py * ARM.ux;
  if (t >= ARM.L - 9 && t <= ARM.L + 1 && d > -3 && d < 3) return { t, d, k: "head" };
  if (t > ARM.L - 6 && t < ARM.L - 1 && d >= 3 && d < 7 && Math.abs(t - (ARM.L - 3.5)) < 1) return { t, d, k: "lift" };
  return null;
};
const onWeight = (x, y) => {
  const px = x + 0.5 - PIV.x, py = y + 0.5 - PIV.y;
  const t = px * ARM.ux + py * ARM.uy, d = px * -ARM.uy + py * ARM.ux;
  return t < -4 && t > -13 && Math.abs(d) < 4 ? { t, d } : null;
};
const armShape = (x, y) => onTube(x, y) || onHead(x, y) || onWeight(x, y) || Math.hypot(x + 0.5 - PIV.x, y + 0.5 - PIV.y) < 9;

function drawArmShadowOnRecord(buf) {
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
    if (!(onTube(x - 2, y - 2) || onHead(x - 2, y - 2))) continue;
    const c = buf.get(x, y), i = VINYL.findIndex((w) => P.col(w) === c);
    if (i > 0) buf.pset(x, y, VINYL[0]);
  }
}

function drawArm(buf) {
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
    const rb = Math.hypot(x + 0.5 - PIV.x, y + 0.5 - PIV.y);
    let c = null;
    if (rb < 9) {                                                 // round base, bevel like a button
      const lit = (-(x + 0.5 - PIV.x) - (y + 0.5 - PIV.y)) / 9;
      c = rb > 8 ? METAL[0] : rb > 6.5 ? METAL[P.band(0.5 + lit * 0.6, 5, x, y, 0.3)] : rb > 5.5 ? METAL[1] : METAL[2];
      if (rb < 3) c = METAL[3];
    }
    const w = onWeight(x, y);
    if (w) c = Math.abs(w.d) > 3 || w.t < -12 ? METAL[0] : w.d < -1 ? METAL[3] : w.d < 1.5 ? METAL[2] : METAL[1];
    const tb = onTube(x, y);
    if (tb) c = tb.d < -0.3 ? METAL[4] : METAL[2];
    const hd = onHead(x, y);
    if (hd) c = hd.k === "lift" ? METAL[3] : Math.abs(hd.d) > 2.2 || hd.t > ARM.L ? METAL[0] : hd.d < 0 ? METAL[2] : METAL[1];
    if (c) buf.pset(x, y, c);
  }
}

function drawKnob(buf, cx, cy) {
  for (let y = cy - 8; y <= cy + 8; y++) for (let x = cx - 8; x <= cx + 8; x++) {
    const dx = x + 0.5 - cx, dy = y + 0.5 - cy, r = Math.hypot(dx, dy);
    if (r > 6) continue;
    const lit = (-dx - dy) / r || 0;
    // flat cap with a lit lip on top-left and a shaded lip bottom-right, like the pixel buttons
    let c = r > 5 ? METAL[0] : r > 4 ? (lit > 0.4 ? METAL[4] : lit < -0.4 ? METAL[1] : METAL[2]) : METAL[3];
    if (Math.abs(dx) < 0.6 && dy < -0.5 && dy > -4.5) c = METAL[0];  // pointer
    buf.pset(x, y, c);
  }
}

function frame(a = 0) {
  const b = new P.Buf(W, H);
  drawPlinth(b);
  drawShadow(b, (x, y) => Math.hypot(x + 0.5 - REC.x, y + 0.5 - REC.y) <= REC.r || armShape(x, y));
  drawRecord(b);
  drawLabel(b, a);
  drawArmShadowOnRecord(b);
  drawArm(b);
  drawKnob(b, 160, 116);
  return N.toIpod(b);
}

module.exports = { frame, W, H, REC, LAB };

if (require.main === module) {
  const f = frame(0.6);
  const info = N.check(f);
  const counts = P.colorCount(f).slice(0, 8);
  console.log("check", info, "top colors", counts.map((c) => (c.share ?? c[2] ?? "").toString().slice(0, 5)));
  const x1 = N.preview([{ buf: f, x: 0, y: 0 }], { scale: 1 });
  const x3 = N.preview([{ buf: f, x: 0, y: 0 }], { scale: 3 });
  const ref = process.env.REF ? P.load(process.env.REF) : null;
  const items = [{ buf: x3, label: "x3" }, { buf: x1, label: "1x", scale: 3 }];
  P.save(P.sheet([{ buf: x3, label: "nano 2G  x3" }, { buf: x1.scaled(1), label: "1x" }]), path.join(OUT, "preview.png"));
  P.save(x1, path.join(OUT, "preview_1x.png"));
  console.log("saved", path.join(OUT, "preview.png"));
}
