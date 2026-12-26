// Parametric turntable scene for the nano 2G (176x132): every moving part is an option,
// so the opening animation and the play screen share one drawing.
"use strict";
const SK = process.env.CODIXEL || require("path").join(__dirname, "lib", "codixel");
const P = require(SK + "/core/pixel.js");
const N = require(SK + "/ipod/ipod.js")(P, "nano2g");

const W = 176, H = 132, TAU = Math.PI * 2;
const unp = (c) => P.unpack(c);

// ---------- palettes (one light: top left) ----------
const WOOD = P.hueRamp(6, { hue: 24, shift: 22, sat: 0.55, satDrop: 0.3, light: [0.16, 0.56] }).map(unp);
const VINYL = [[8, 8, 12], [18, 18, 26], [30, 31, 42], [48, 50, 66], [82, 86, 106], [130, 134, 152]];
const MAT = [[30, 22, 20], [48, 36, 32], [62, 48, 42], [80, 64, 56]];          // empty platter, felt
const RED = P.hueRamp(4, { hue: 356, shift: 16, sat: 0.72, satDrop: 0.2, light: [0.3, 0.55] }).map(unp);
const CREAM = [238, 226, 198];
// one label per song, all muted vintage inks; the cream mark reads on every one
const LABELS = [
  RED,
  P.hueRamp(4, { hue: 40, shift: 14, sat: 0.62, satDrop: 0.2, light: [0.3, 0.52] }).map(unp),   // mustard
  P.hueRamp(4, { hue: 178, shift: 14, sat: 0.42, satDrop: 0.2, light: [0.22, 0.42] }).map(unp),  // teal
  P.hueRamp(4, { hue: 214, shift: 14, sat: 0.45, satDrop: 0.2, light: [0.2, 0.4] }).map(unp),   // navy
];
const METAL = P.hueRamp(5, { hue: 40, shift: 30, sat: 0.22, satDrop: 0.4, light: [0.22, 0.86] }).map(unp);
const KRAFT = P.hueRamp(5, { hue: 34, shift: 18, sat: 0.38, satDrop: 0.35, light: [0.3, 0.78] }).map(unp);
const VELVET = [[70, 18, 24], [104, 30, 36], [138, 46, 50]];
const DUST = [[150, 146, 138], [196, 190, 178]];
const FRAME = [22, 16, 14];
const INK = [58, 38, 26];

// ---------- fixed geometry ----------
const PL = { x0: 3, y0: 3, x1: 172, y1: 128, r: 5 };
const HOME = { x: 64.5, y: 66.5 };       // record center on the platter
const RR = 57, LAB = 18;
const PIV = { x: 150, y: 30 }, ARM_L = 79;
const angTo = (x, y) => Math.atan2(y - PIV.y, x - PIV.x);
const ARM_REST = angTo(160, 108);        // parked on the rest post, right side
const ARM_PLAY = (() => {                // angle where the stylus sits on the lead-in groove (r = 53)
  let best = 0, err = 1e9;
  for (let a = ARM_REST; a < ARM_REST + 1.2; a += 0.0005) {
    const tx = PIV.x + Math.cos(a) * ARM_L, ty = PIV.y + Math.sin(a) * ARM_L;
    const e = Math.abs(Math.hypot(tx - HOME.x, ty - HOME.y) - 53);
    if (e < err) { err = e; best = a; }
  }
  return best;
})();

const inRound = (x, y, b) => {
  if (x < b.x0 || x > b.x1 || y < b.y0 || y > b.y1) return false;
  const cx = x < b.x0 + b.r ? b.x0 + b.r : x > b.x1 - b.r ? b.x1 - b.r : x;
  const cy = y < b.y0 + b.r ? b.y0 + b.r : y > b.y1 - b.r ? b.y1 - b.r : y;
  return (x - cx) ** 2 + (y - cy) ** 2 <= b.r * b.r + 0.5;
};

// ---------- static base: wood + empty platter (drawn once, cached) ----------
let BASE = null;
function base() {
  if (BASE) return BASE;
  const b = new P.Buf(W, H);
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
    if (!inRound(x, y, PL)) { b.pset(x, y, FRAME); continue; }
    const edge = !inRound(x - 1, y, PL) || !inRound(x + 1, y, PL) || !inRound(x, y - 1, PL) || !inRound(x, y + 1, PL);
    if (edge) { b.pset(x, y, WOOD[0]); continue; }
    const top = !inRound(x, y - 2, PL) || !inRound(x - 2, y, PL);
    const bot = !inRound(x, y + 3, PL) || !inRound(x + 2, y, PL);
    const g = P.fbm(x * 0.018, y * 0.42, 3, 7), streak = P.fbm(x * 0.05, y * 0.9, 2, 3);
    let v = 0.42 + (g - 0.5) * 0.9 + (streak - 0.5) * 0.25 - (y / H) * 0.12;
    if (top) v = 0.98;
    if (bot) v = Math.min(v, 0.12);
    let i = P.band(P.clamp(v), WOOD.length, x, y, 0.25);
    if ((y === 44 || y === 87) && !top && !bot) i = Math.max(0, i - 2);
    b.pset(x, y, WOOD[i]);
  }
  // platter shadow, then the felt mat with a lit rim
  shadowOnWood(b, (x, y) => Math.hypot(x + 0.5 - HOME.x, y + 0.5 - HOME.y) <= RR - 1, 2);
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
    const dx = x + 0.5 - HOME.x, dy = y + 0.5 - HOME.y, r = Math.hypot(dx, dy);
    if (r > RR - 1) continue;
    const lit = Math.cos(Math.atan2(dy, dx) + 2.36);
    let c = r > RR - 2 ? MAT[0] : r > RR - 4 ? (lit > 0.3 ? MAT[3] : lit < -0.3 ? MAT[1] : MAT[2]) : MAT[1];
    if (r < RR - 6 && Math.floor(r) % 6 === 0) c = MAT[2];                // felt rings, faint
    if (r < 2.2) c = METAL[3];
    if (r < 1.1) c = METAL[4];
    b.pset(x, y, c);
  }
  // arm rest post
  for (let y = 100; y < 116; y++) for (let x = 152; x < 168; x++) {
    const r = Math.hypot(x + 0.5 - 160, y + 0.5 - 108);
    if (r < 4) b.pset(x, y, r > 3 ? METAL[0] : r > 2 ? METAL[2] : METAL[1]);
  }
  BASE = b;
  return b;
}

function shadowOnWood(buf, shapeFn, off) {
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
    if (!inRound(x, y, PL) || !shapeFn(x - off, y - off)) continue;
    const c = buf.get(x, y);
    let i = WOOD.findIndex((w) => P.col(w) === c);
    if (i > 0) { buf.pset(x, y, WOOD[Math.max(0, i - 2)]); continue; }
    i = MAT.findIndex((w) => P.col(w) === c);
    if (i > 0) buf.pset(x, y, MAT[0]);
  }
}

// ---------- record ----------
// scuffs that live on the vinyl and turn with it (record space: angle th - a).
// On the device: the record is static, only these few pixels are redrawn each frame.
const SCUFFS = (() => { const R = P.rng(33), out = [];
  for (let i = 0; i < 9; i++) out.push({ r: 23 + Math.floor(R() * 30), t: R() * TAU, len: 0.18 + R() * 0.35, up: i % 3 === 0 ? 2 : 1 });
  return out; })();
function drawRecord(buf, cx, cy, a, shine, L) {
  for (let y = Math.floor(cy - RR - 1); y <= cy + RR + 1; y++) for (let x = Math.floor(cx - RR - 1); x <= cx + RR + 1; x++) {
    if (x < 0 || y < 0 || x >= W || y >= H) continue;
    const dx = x + 0.5 - cx, dy = y + 0.5 - cy, r = Math.hypot(dx, dy);
    if (r > RR) continue;
    const th = Math.atan2(dy, dx);
    let c;
    if (r <= LAB - 0.4) c = labelColor(dx, dy, r, a, L);
    else {
      const s = Math.pow(Math.abs(Math.cos(th + 2.36)), 6);
      let i;
      if (r > RR - 1) i = 0;
      else if (r > RR - 3) { const lit = Math.cos(th + 2.36); i = lit > 0.3 ? 4 : lit > -0.3 ? 3 : 2; }
      else if (r < LAB + 3) i = 1;
      else {
        const gap = [27, 35, 43].some((g) => Math.abs(r - g) < 0.7);
        const groove = Math.floor(r) % 2 === 0;
        const b = P.band(0.15 + s * 0.75, 5, x, y, 0.3);
        i = Math.max(1, gap ? Math.max(0, b - 1) : groove ? Math.min(5, b + (s > 0.4 ? 1 : 0)) : b);
        for (const m of SCUFFS) if (Math.abs(r - m.r) < 0.6) {
          const d = (((th - a - m.t) % TAU) + TAU) % TAU;
          if (d < m.len) i = Math.min(5, i + m.up);
        }
        // a quick glint that sweeps round once the record is clean
        if (shine != null) {
          const d = Math.abs(((th - shine + 3 * Math.PI) % TAU) - Math.PI);
          if (d < 0.22 && groove) i = 5; else if (d < 0.4 && groove) i = Math.max(i, 4);
        }
      }
      c = VINYL[i];
    }
    buf.pset(x, y, c);
  }
}

function labelColor(dx, dy, r, a, L = RED) {
  let c;
  if (r > LAB - 1.5) c = L[0];
  else {
    const lit = (-dx - dy) / (LAB * 1.41);
    c = L[P.band(0.62 + lit * 0.35, L.length, Math.round(dx + 64), Math.round(dy + 66), 0.25)];
  }
  const ca = Math.cos(-a), sa = Math.sin(-a), u = dx * ca - dy * sa, v = dx * sa + dy * ca;
  if (Math.abs(v) < 1.3 && u > 6 && u < 13) c = CREAM;
  if (Math.hypot(u + 10, v) < 1.4) c = CREAM;
  if (Math.abs(r - 14) < 0.45) c = L[0];
  if (r < 2.2) c = METAL[3];
  if (r < 1.1) c = METAL[4];
  return c;
}

// dust specks fixed to the record; cleared ones are skipped
const SPECKS = (() => {
  const rnd = P.rng(11), out = [];
  for (let i = 0; i < 70; i++) out.push({ r: LAB + 4 + rnd() * (RR - LAB - 8), a: rnd() * TAU, big: rnd() < 0.25, rank: rnd() });
  return out;
})();
function drawDust(buf, cx, cy, spin, cleared) {
  for (const s of SPECKS) {
    if (cleared(s)) continue;
    const a = s.a + spin, x = Math.round(cx + Math.cos(a) * s.r - 0.5), y = Math.round(cy + Math.sin(a) * s.r - 0.5);
    buf.pset(x, y, DUST[s.big ? 1 : 0]);
    if (s.big) buf.pset(x + 1, y, DUST[0]);
  }
}

// ---------- tonearm (drawn with lines at runtime on the device too) ----------
function armParts(ang) {
  const ux = Math.cos(ang), uy = Math.sin(ang);
  const local = (x, y) => { const px = x + 0.5 - PIV.x, py = y + 0.5 - PIV.y; return { t: px * ux + py * uy, d: px * -uy + py * ux }; };
  return {
    tube: (x, y) => { const q = local(x, y); return q.t > 4 && q.t < ARM_L - 8 && Math.abs(q.d) < 1.3 ? q : null; },
    head: (x, y) => {
      const q = local(x, y);
      if (q.t >= ARM_L - 9 && q.t <= ARM_L + 1 && q.d > -3 && q.d < 3) return { ...q, k: "head" };
      if (q.t > ARM_L - 6 && q.t < ARM_L - 1 && q.d >= 3 && q.d < 7 && Math.abs(q.t - (ARM_L - 3.5)) < 1) return { ...q, k: "lift" };
      return null;
    },
    weight: (x, y) => { const q = local(x, y); return q.t < -4 && q.t > -13 && Math.abs(q.d) < 4 ? q : null; },
  };
}
// the arm pivot: fixed on the deck, the arm turns on top of it
function pivotColor(x, y) {
  const rb = Math.hypot(x + 0.5 - PIV.x, y + 0.5 - PIV.y);
  if (rb >= 9) return null;
  const lit = (-(x + 0.5 - PIV.x) - (y + 0.5 - PIV.y)) / 9;
  let c = rb > 8 ? METAL[0] : rb > 6.5 ? METAL[P.band(0.5 + lit * 0.6, 5, x, y, 0.3)] : rb > 5.5 ? METAL[1] : METAL[2];
  if (rb < 3) c = METAL[3];
  return c;
}
function drawArm(buf, ang, lift) {
  const A = armParts(ang), off = 2 + Math.round(lift * 4);
  // shadow: on wood, mat or vinyl, offset grows as the arm lifts
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
    const sx = x - off, sy = y - off;
    if (!(A.tube(sx, sy) || A.head(sx, sy) || A.weight(sx, sy))) continue;
    const c = buf.get(x, y);
    let i = VINYL.findIndex((w) => P.col(w) === c);
    if (i > 0) { buf.pset(x, y, VINYL[0]); continue; }
    i = WOOD.findIndex((w) => P.col(w) === c);
    if (i > 0) { buf.pset(x, y, WOOD[Math.max(0, i - 2)]); continue; }
    i = MAT.findIndex((w) => P.col(w) === c);
    if (i > 0) buf.pset(x, y, MAT[0]);
  }
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
    let c = pivotColor(x, y);
    const w = A.weight(x, y);
    if (w) c = Math.abs(w.d) > 3 || w.t < -12 ? METAL[0] : w.d < -1 ? METAL[3] : w.d < 1.5 ? METAL[2] : METAL[1];
    const tb = A.tube(x, y);
    if (tb) c = tb.d < -0.3 ? METAL[4] : METAL[2];
    const hd = A.head(x, y);
    if (hd) c = hd.k === "lift" ? METAL[3] : Math.abs(hd.d) > 2.2 || hd.t > ARM_L ? METAL[0] : hd.d < 0 ? METAL[2] : METAL[1];
    if (c) buf.pset(x, y, c);
  }
}

// speed knob: ang 0 = 33 (points up-left), 1 = 45 (points up-right); the tick it points at is lit red
const KNOB_A = [-Math.PI * 0.75, -Math.PI * 0.25];
function drawKnob(buf, cx, cy, k = 0) {
  const ang = KNOB_A[0] + (KNOB_A[1] - KNOB_A[0]) * k, ux = Math.cos(ang), uy = Math.sin(ang);
  KNOB_A.forEach((a, i) => {
    const x = Math.round(cx - 0.5 + Math.cos(a) * 8.5), y = Math.round(cy - 0.5 + Math.sin(a) * 8.5);
    const on = Math.abs(k - i) < 0.5;
    const o = i ? 0 : -1;  // 2x2 lamp; the lit one glows red, the other is a dark socket
    for (const [ax, ay] of [[0, 0], [1, 0], [0, 1], [1, 1]]) buf.pset(x + o + ax, y + ay - 1, on ? (ax + ay === 0 ? RED[3] : RED[1]) : WOOD[0]);
  });
  for (let y = cy - 8; y <= cy + 8; y++) for (let x = cx - 8; x <= cx + 8; x++) {
    const dx = x + 0.5 - cx, dy = y + 0.5 - cy, r = Math.hypot(dx, dy);
    if (r > 6) continue;
    const lit = (-dx - dy) / r || 0;
    let c = r > 5 ? METAL[0] : r > 4 ? (lit > 0.4 ? METAL[4] : lit < -0.4 ? METAL[1] : METAL[2]) : METAL[3];
    const t = dx * ux + dy * uy, d = Math.abs(dx * -uy + dy * ux);
    if (t > 0.5 && t < 4.6 && d < 0.75) c = METAL[0];
    buf.pset(x, y, c);
  }
}

// ---------- velvet record brush, lying radially on the record ----------
const BRUSH_ANG = Math.PI * 0.86;  // left side, a little below center
function drawBrush(buf, cx, cy, slide) {
  const ux = Math.cos(BRUSH_ANG), uy = Math.sin(BRUSH_ANG);
  const ox = ux * slide * 70, oy = uy * slide * 70;     // slides out along its own axis
  for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) {
    const px = x + 0.5 - cx - ox, py = y + 0.5 - cy - oy;
    const t = px * ux + py * uy, d = px * -uy + py * ux;   // t: out from the center, d: across
    let c = null;
    if (t > 24 && t < 54 && Math.abs(d) < 5) {            // pad: wood block with velvet underneath
      c = Math.abs(d) > 4 ? WOOD[0] : d < -2 ? WOOD[4] : WOOD[3];
      if (Math.abs(d) <= 2 && t > 26 && t < 52) c = d < 0 ? VELVET[2] : VELVET[1];
      if (t < 25 || t > 53) c = WOOD[0];
    } else if (t >= 54 && t < 80 && Math.abs(d) < 1.6) {   // handle
      c = Math.abs(d) > 1 ? WOOD[0] : d < 0 ? WOOD[5] : WOOD[3];
    }
    if (c) buf.pset(x, y, c);
  }
}

// ---------- paper sleeve with a die-cut hole (the label peeks through) ----------
const SL = 117;   // odd, so the hole is centred on a pixel like the record
const TITLE = process.env.TITLE || "SIDE A";
function drawSleeve(buf, sx, sy, title = TITLE, artist) {
  const hx = sx + SL / 2, hy = sy + SL / 2;
  for (let y = sy; y < sy + SL; y++) for (let x = sx; x < sx + SL; x++) {
    if (x < 0 || y < 0 || x >= W || y >= H) continue;
    const r = Math.hypot(x + 0.5 - hx, y + 0.5 - hy);
    if (r < LAB + 1) continue;                                           // the hole
    const lx = x - sx, ly = y - sy;
    let c;
    if (lx === 0 || ly === 0 || lx === SL - 1 || ly === SL - 1) c = KRAFT[0];
    else if (lx === 1 || ly === 1) c = KRAFT[4];                         // lit lip
    else if (lx === SL - 2 || ly === SL - 2) c = KRAFT[1];
    else c = KRAFT[P.band(0.64 - ((lx + ly) / (2 * SL)) * 0.2, 5, lx, ly, 0.2)];  // plain paper, lit top left, moves with the sleeve
    if (r < LAB + 2) c = KRAFT[1];                                       // cut edge of the hole
    buf.pset(x, y, c);
  }
  // English reads left to right from the top left; Hebrew from the top right
  if (/[\u0590-\u05ff]/.test(title)) HF.draw(buf, sx + SL - 9, sy + 8, title, INK);
  else HF.draw(buf, sx + 8 + HF.width(title), sy + 8, [...title].reverse().join(""), INK);
  if (artist) HF.draw(buf, sx + SL - 9, sy + 16, artist, KRAFT[0]);
  P.text(buf, sx + 9, sy + SL - 13, "33", RED[1], 1);
}

// ---------- compose ----------
// opt: rec {x, y, lift 0..1, a, shine, dust: fn|null} | null, arm {ang, lift}, brush slide|null, sleeve {x, y}|null, dim 0..1
// masking tape on the wood, top right: the song title, typed in ink.
// text: string; shown: how many letters are typed (typewriter); scroll: px the text has moved left.
const HF = require("./hfont.js")(P);
const TAPE = { x0: 121, y0: 6, x1: 169, y1: 15 };
const TAPE_C = P.hueRamp(4, { hue: 44, shift: 14, sat: 0.32, satDrop: 0.3, light: [0.62, 0.86] }).map((c) => P.unpack(P.col(c)));
function drawTape(buf, t) {
  const { x0, y0, x1, y1 } = TAPE;
  const torn = (y, side) => ((y * 7 + side * 3) % 5 < 2 ? 1 : 0);        // ragged torn ends
  for (let y = y0; y <= y1; y++) {
    for (let x = x0 + torn(y, 0); x <= x1 - torn(y, 1); x++) {
      let i = P.band(0.55 - (y - y0) / (y1 - y0) * 0.35 + P.fbm(x * 0.15, y * 0.4) * 0.15, 4, x, y, 0.2);
      if (y === y0) i = 3; if (y === y1) i = 0;
      buf.pset(x, y, TAPE_C[i]);
    }
    buf.pset(x1 - torn(y, 1) + 1, y + 1, WOOD[0]);                          // thin shadow on the right
  }
  for (let x = x0 + 1; x <= x1; x++) buf.pset(x, y1 + 1, WOOD[0]);         // and below
  // text, clipped to the tape window
  const txt = [...(t.text || '')].slice(0, t.shown == null ? 999 : t.shown).join('');
  const tb = new P.Buf(x1 - x0 - 5, 6);
  if (/[\u0590-\u05ff]/.test(txt) || !/[A-Za-z]/.test(txt))
    HF.draw(tb, tb.w - 1 + (t.scroll || 0), 0, txt, INK);                  // Hebrew: right to left; scroll pushes right
  else HF.draw(tb, HF.width(txt) - 1 - (t.scroll || 0), 0, [...txt].reverse().join(""), INK);  // English: from the left
  for (let y = 0; y < 6; y++) for (let x = 0; x < tb.w; x++) if (tb.px[y * tb.w + x]) buf.pset(x0 + 3 + x, y0 + 3 + y, INK);
}
// index card: slides up from the bottom when the needle drops, title + artist, then away.
const CARD = { x: 16, w: 100, h: 24, yUp: 104 };
function drawCard(buf, c) {
  const x0 = CARD.x, y0 = Math.round(c.y), w = CARD.w, h = CARD.h;
  for (let y = y0 + 2; y < y0 + h + 2; y++) for (let x = x0 + 2; x < x0 + w + 2; x++) {   // soft drop shadow
    if (x < 0 || y < 0 || x >= W || y >= H) continue;
    const [r, g, b] = P.unpack(buf.px[y * W + x]); buf.pset(x, y, [r * 0.55 | 0, g * 0.55 | 0, b * 0.55 | 0]);
  }
  for (let y = y0; y < y0 + h; y++) for (let x = x0; x < x0 + w; x++) {
    if (y >= H) continue;
    const ly = y - y0, lx = x - x0;
    let col = TAPE_C[P.band(0.75 - (lx + ly) / (w + h) * 0.3, 4, x, y, 0.2)];
    if (ly === 5) col = RED[2];                                            // the red rule of an index card
    if (ly === 14) col = [150, 170, 190];                                  // a faint blue line
    if (lx === 0 || ly === 0 || lx === w - 1) col = TAPE_C[0];
    buf.pset(x, y, col);
  }
  HF.draw(buf, x0 + w - 5, y0 + 7, c.title || '', INK);
  HF.draw(buf, x0 + w - 5, y0 + 16, c.artist || '', KRAFT[0]);
}
function frame(opt = {}) {
  const b = new P.Buf(W, H);
  b.px.set(base().px);
  drawKnob(b, 160, 120, opt.knob || 0);
  const rec = opt.rec;
  if (opt.sleeve) shadowOnWood(b, (x, y) => x >= opt.sleeve.x && x < opt.sleeve.x + SL && y >= opt.sleeve.y && y < opt.sleeve.y + SL, 4);
  for (const r of [opt.rec2, rec]) if (r) {
    const rec = r;
    const off = 2 + Math.round((rec.lift || 0) * 4);
    shadowOnWood(b, (x, y) => Math.hypot(x + 0.5 - rec.x, y + 0.5 - rec.y) <= RR, off);
    drawRecord(b, rec.x, rec.y, rec.a || 0, rec.shine, rec.label);
    if (rec.dust) drawDust(b, rec.x, rec.y, rec.a || 0, rec.dust);
  }
  if (opt.brush != null) drawBrush(b, HOME.x, HOME.y, opt.brush);
  const arm = opt.arm || { ang: ARM_REST, lift: 0 };
  drawArm(b, arm.ang, arm.lift);
  if (opt.tape) drawTape(b, opt.tape);
  if (opt.card) drawCard(b, opt.card);
  if (opt.sleeve) drawSleeve(b, Math.round(opt.sleeve.x), Math.round(opt.sleeve.y), opt.sleeve.title, opt.sleeve.artist);
  let out = b;
  if (opt.dim) {                     // preview only: on the device this is the backlight
    const k = 1 - opt.dim;
    out = new P.Buf(W, H);
    for (let i = 0; i < b.px.length; i++) { const [r, g, bb] = P.unpack(b.px[i]); out.px[i] = P.rgb(r * k | 0, g * k | 0, bb * k | 0); }
  }
  return N.toIpod(out);
}

module.exports = { base, drawKnob, pivotColor, drawSleeve, shadowOnWood, drawBrush, WOOD, MAT, KRAFT, INK, VELVET, DUST, PL, inRound, armParts, VINYL, SCUFFS, RED, CREAM, METAL, labelColor, TAPE, CARD, HF, LABELS, P, N, W, H, TAU, HOME, RR, LAB, SL, PIV, ARM_L, ARM_REST, ARM_PLAY, BRUSH_ANG, SPECKS, frame };
