// Exports the opening and closing animations for the plugin as src/turntable_anim.h.
// Nothing is stored as frames. The plugin draws every frame from parts (deck, record,
// sleeve, brush, arm, dust) using a small table per frame: where each part is.
// The tables come from intro.js / outro.js, so the timing is the approved one.
// Run after export_c.js (it reuses its record table). Also writes reference frames
// to build/ for src/anim_check.c.
"use strict";
const fs = require("fs"), path = require("path");
const S = require("./scene.js");
const I = require("./intro.js"), O = require("./outro.js");
const { P, N, W, H, TAU, HOME, RR, SL, PIV, ARM_L, BRUSH_ANG, SPECKS, frame } = S;

const rgb565 = ([r, g, b]) => ((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3);
const px565 = (c) => rgb565(P.unpack(c));
const A24 = (a) => Math.round(a / TAU * (1 << 24));
const Q16 = (v) => Math.round(v * 65536);

// deck without record, arm or tape: wood, platter, rest post, knob at 33, arm pivot
const b = new P.Buf(W, H);
b.px.set(S.base().px);
S.drawKnob(b, 160, 120, 0);
for (let y = 0; y < H; y++) for (let x = 0; x < W; x++) { const c = S.pivotColor(x, y); if (c) b.pset(x, y, c); }
const deck = N.toIpod(b);

// palettes the shadows look up (must stay distinct in RGB565)
const pal = { WOOD: S.WOOD, MAT: S.MAT, VINYL: S.VINYL };
const seen = new Map([[px565(deck.px[0]), "FRAME"]]);
for (const [n, ramp] of Object.entries(pal)) ramp.forEach((c, i) => {
  const k = rgb565(c);
  if (seen.has(k)) throw new Error(`${n}[${i}] collides with ${seen.get(k)} in RGB565`);
  seen.set(k, `${n}[${i}]`);
});

// sleeve sprite as palette indices (0 = clear: the hole and outside)
const sb = new P.Buf(W, H);
S.drawSleeve(sb, 0, 0);
const sleevePal = [null];
const sleeveIdx = [];
for (let y = 0; y < SL; y++) for (let x = 0; x < SL; x++) {
  const c = sb.px[y * W + x];
  if (!(c >>> 24)) { sleeveIdx.push(0); continue; }
  const k = px565(P.col(N.toIpod(Object.assign(new P.Buf(1, 1), { px: new Uint32Array([c]) })).px[0]));
  let i = sleevePal.indexOf(k);
  if (i < 0) { i = sleevePal.length; sleevePal.push(k); }
  sleeveIdx.push(i);
}

// brush: bounding box at rest (slide 0), around the record centre
const bux = Math.cos(BRUSH_ANG), buy = Math.sin(BRUSH_ANG);
let bx0 = W, by0 = H, bx1 = 0, by1 = 0;
for (const t of [24, 80]) for (const d of [-5, 5]) {
  const x = HOME.x + t * bux - d * buy, y = HOME.y + t * buy + d * bux;
  bx0 = Math.min(bx0, Math.floor(x) - 2); bx1 = Math.max(bx1, Math.ceil(x) + 2);
  by0 = Math.min(by0, Math.floor(y) - 2); by1 = Math.max(by1, Math.ceil(y) + 2);
}

// one row per frame: where everything is
const NONE = -32768;
function row(o) {
  const r = { sx: NONE, sy: NONE, rec: 0, rox: 0, roy: 0, roff: 0, brush: 0, bx: 0, by: 0, aux: 0, auy: 0, aoff: 2, shine: -1, dim: 256 };
  if (o.sleeve) { r.sx = o.sleeve.x; r.sy = o.sleeve.y; }
  if (o.rec) {
    r.rec = 1; r.rox = Math.round(o.rec.x - HOME.x); r.roy = Math.round(o.rec.y - HOME.y);
    if (Math.abs(r.rox - (o.rec.x - HOME.x)) > 1e-9 || Math.abs(r.roy - (o.rec.y - HOME.y)) > 1e-9) throw new Error("record not on whole pixels");
    r.roff = 2 + Math.round((o.rec.lift || 0) * 4);
    if (o.rec.shine != null) r.shine = Math.round(((o.rec.shine % TAU) + TAU) % TAU / TAU * 65536) & 0xffff;
  }
  if (o.brush != null) { r.brush = 1; r.bx = Q16(bux * o.brush * 70); r.by = Q16(buy * o.brush * 70); }
  const arm = o.arm || { ang: S.ARM_REST, lift: 0 };
  r.aux = Q16(Math.cos(arm.ang)); r.auy = Q16(Math.sin(arm.ang)); r.aoff = 2 + Math.round(arm.lift * 4);
  r.dim = Math.round((1 - (o.dim || 0)) * 256);
  return r;
}
const T = I.T;
const introPre = [], introPost = [];
for (let f = 0; f <= T.clean[0]; f++) introPre.push(row(I.at(f)));
for (let f = T.clean[1]; f <= T.touch + 6; f++) introPost.push(row(I.at(f)));
// during cleaning only the spin and the dust change
for (const f of [T.clean[0] + 1, T.clean[1] - 1]) {
  const a = JSON.stringify(row(I.at(f))), z = JSON.stringify(introPre[introPre.length - 1]);
  if (a !== z) throw new Error("cleaning frames differ " + f);
}
const outro = [];
for (let f = 0; f < O.T.end; f++) outro.push(row(O.at(f)));

// spin: table up to the end of the spin-up, then steady 33 1/3
const SPIN_N = T.land[0] + 27;
const spinTab = [];
for (let f = 0; f < SPIN_N; f++) spinTab.push(A24(I.at(f).rec.a));
const REV24_Q8 = Math.round(I.REV_PER_F * (1 << 24) * 256);
const spinC = (f) => f < SPIN_N ? spinTab[f] : spinTab[SPIN_N - 1] + Math.round((f - SPIN_N + 1) * REV24_Q8 / 256);
for (const f of [100, 150, 190]) if (Math.abs(spinC(f) - A24(I.at(f).rec.a)) > 2) throw new Error("spin drift " + f);
const outroSpin = []; for (let f = 0; f < O.T.end; f++) outroSpin.push(A24(O.at(f).rec ? O.at(f).rec.a : O.spinAt(f)));

// ---------- write the header ----------
const hex = (a, n) => a.map((v) => "0x" + (v >>> 0).toString(16).padStart(n, "0"));
const wrap = (a) => a.join(",").replace(/((?:[^,]*,){16})/g, "$1\n");
const fr = (r) => `{${r.sx},${r.sy},${r.rec},${r.rox},${r.roy},${r.roff},${r.brush},${r.bx},${r.by},${r.aux},${r.auy},${r.aoff},${r.shine},${r.dim}}`;
let out = `/* generated by art/export_anim.js — do not edit */\n`;
out += `#define SLEEVE_N ${SL}\n#define ANIM_NONE (${NONE})\n`;
out += `#define PIV_X2 ${PIV.x * 2}\n#define PIV_Y2 ${PIV.y * 2}\n#define ARM_L ${ARM_L}\n`;
out += `#define BRUSH_UX ${Q16(bux)}\n#define BRUSH_UY ${Q16(buy)}\n#define BRUSH_X0 ${bx0}\n#define BRUSH_Y0 ${by0}\n#define BRUSH_X1 ${bx1}\n#define BRUSH_Y1 ${by1}\n`;
out += `static const uint16_t deck565[${W * H}] = {\n${wrap(hex([...deck.px].map(px565), 4))}};\n`;
for (const [n, ramp] of Object.entries({ wood565: S.WOOD, mat565: S.MAT, metal565: S.METAL, velvet565: S.VELVET, dust565: S.DUST }))
  out += `static const uint16_t ${n}[${ramp.length}] = {${hex(ramp.map(rgb565), 4)}};\n`;
out += `static const uint16_t sleeve_pal[${sleevePal.length}] = {0,${hex(sleevePal.slice(1), 4)}};\n`;
out += `static const uint8_t sleeve_idx[${SL * SL}] = {\n${wrap(sleeveIdx)}};\n`;
out += `/* dust specks on the record: radius (1/256 px), angle (2^24 = one turn), big, rank (1/65536) */\n`;
out += `#define N_SPECK ${SPECKS.length}\n`;
out += `static const struct { uint16_t r; uint32_t a; uint8_t big; uint16_t rank; } specks[N_SPECK] = {\n${SPECKS.map((s) => `{${Math.round(s.r * 256)},${A24(s.a) & 0xffffff},${s.big ? 1 : 0},${Math.min(65535, Math.round(s.rank * 65536))}}`).join(",\n")}};\n`;
out += `#define BRUSH24 ${A24(BRUSH_ANG) & 0xffffff}\n`;
out += `/* one row per frame. sx,sy: sleeve (ANIM_NONE = none); rec, rox,roy: record offset from the platter,
   roff: its shadow offset; brush, bx,by: brush offset (1/65536 px); aux,auy: arm direction (1/65536),
   aoff: arm shadow offset; shine: glint angle (65536 = one turn, -1 = none); dim: light (256 = full) */\n`;
out += `struct anim_f { int16_t sx, sy; int8_t rec; int16_t rox, roy; int8_t roff, brush; int32_t bx, by, aux, auy; int8_t aoff; int32_t shine; int16_t dim; };\n`;
out += `#define INTRO_CLEAN ${T.clean[0]}\n#define INTRO_LOAD_MIN ${T.clean[1] - T.clean[0] - I.LOAD}\n#define INTRO_BRUSH_OUT_AFTER_CLEAN ${T.brushOut[0] - T.clean[1]}\n`;
out += `#define INTRO_TOUCH_AFTER_CLEAN ${T.touch - T.clean[1]}\n#define INTRO_POST_N ${introPost.length}\n`;
out += `#define MIN_CLEAN_FRAMES ${Math.ceil(1 / I.REV_PER_F)}\n`;
out += `static const struct anim_f intro_pre[${introPre.length}] = {\n${introPre.map(fr).join(",\n")}};\n`;
out += `static const struct anim_f intro_post[INTRO_POST_N] = {\n${introPost.map(fr).join(",\n")}};\n`;
out += `#define SPIN_N ${SPIN_N}\n#define REV24_Q8 ${REV24_Q8}\n`;
out += `static const uint32_t intro_spin[SPIN_N] = {${spinTab}};\n`;
out += `#define OUTRO_N ${outro.length}\n#define OUTRO_LIFT_END ${O.T.lift[1]}\n`;
out += `static const struct anim_f outro_f[OUTRO_N] = {\n${outro.map(fr).join(",\n")}};\n`;
out += `static const uint32_t outro_spin[OUTRO_N] = {${outroSpin}};\n`;
fs.writeFileSync(path.join(__dirname, "..", "plugin", "turntable_anim.h"), out);

// reference frames, without the dimming (the device dims in its own way)
const refs = [];
const save = (name, o) => {
  const f = frame({ ...o, dim: 0 });
  fs.writeFileSync(path.join(__dirname, "..", "build", name + ".bin"), Buffer.from(new Uint16Array([...f.px].map(px565)).buffer));
  refs.push(name);
};
for (const f of [5, 20, 30, 35, 45, 55, 60, 66, 70, 100, 125, 133, 137, 145, 160, 180, 188]) save(`intro_${f}`, I.at(f));
for (const f of [3, 15, 30, 45, 52, 60, 68, 75, 85, 100]) save(`outro_${f}`, O.at(f));
console.log("intro pre", introPre.length, "post", introPost.length, "outro", outro.length, "sleeve colors", sleevePal.length - 1,
  "brush box", bx0, by0, bx1, by1, "refs", refs.length, "load", I.LOAD, "clean", T.clean, "touch", T.touch);

// ---------- song change, labels, tape and font (second header) ----------
{
  const CH = require("./change.js");
  const { TAPE, HF, LABELS, INK } = S;
  // one row per frame for a forward change (back = mirrored); old and new record
  const rows = [];
  for (let f = 0; f < CH.C.len; f++) {
    const o = CH.change(f, +1, LABELS[0], LABELS[1], 0);
    const recs = Array.isArray(o.rec) ? o.rec : [o.rec];
    const r = { ox0: NONE, off0: 0, ox1: NONE, off1: 0, aoff: 2 + Math.round(o.arm.lift * 4), dim: Math.round((1 - o.dim) * 256) };
    for (const q of recs) {
      if (!q) continue;
      const ox = Math.round(q.x - HOME.x), off = 2 + Math.round((q.lift || 0) * 4);
      if (q.label === LABELS[0]) { r.ox0 = ox; r.off0 = off; } else { r.ox1 = ox; r.off1 = off; }
    }
    rows.push(r);
  }
  const lab = LABELS.map((L) => L.map((c) => rgb565(P.unpack(P.col(c)))));
  // tape: blank tape over the deck, box x0..x1+1, y0..y1+1
  const tb = new P.Buf(W, H); tb.px.set(deck.px);
  const blank = S.frame({ arm: { ang: S.ARM_REST, lift: 0 }, tape: { text: "", shown: 0 } });
  const TX0 = TAPE.x0, TY0 = TAPE.y0, TX1 = TAPE.x1 + 1, TY1 = TAPE.y1 + 1, TW = TX1 - TX0 + 1, TH = TY1 - TY0 + 1;
  const tapePx = [];
  for (let y = TY0; y <= TY1; y++) for (let x = TX0; x <= TX1; x++) tapePx.push(px565(blank.px[y * W + x]));
  // font: every glyph of hfont plus digits and Latin capitals
  const glyphs = [];
  const addG = (ch, rows) => glyphs.push({ cp: ch.codePointAt(0), w: rows[0].length, rows: rows.map((r) => [...r].reduce((m, c, i) => m | (c === "1" ? 1 << i : 0), 0)) });
  for (const [ch, rws] of Object.entries(HF.G)) addG(ch, rws);
  for (const [ch, f] of Object.entries(P.FONT)) if (!HF.G[ch]) addG(ch, [0, 1, 2, 3, 4].map((j) => f.slice(j * 3, j * 3 + 3).replace(/0/g, ".")));
  let o2 = `/* generated by art/export_anim.js — do not edit */\n`;
  o2 += `#define LABEL_N ${lab.length}\nstatic const uint16_t label565[LABEL_N][${lab[0].length}] = {${lab.map((l) => `{${hex(l, 4)}}`).join(",")}};\n`;
  o2 += `/* song change, forward. ox0/off0: old record x offset and shadow, ox1/off1: the new one (ANIM_NONE = off screen) */\n`;
  o2 += `struct change_f { int16_t ox0, ox1; int8_t off0, off1, aoff; int16_t dim; };\n`;
  o2 += `#define CHANGE_N ${rows.length}\n#define CHANGE_LIFT_END ${CH.C.lift[1]}\n#define CHANGE_LAND ${CH.C.land[0]}\n#define CHANGE_DROP ${CH.C.drop[0]}\n`;
  o2 += `#define ARM_PLAY_UX ${Q16(Math.cos(S.ARM_PLAY))}\n#define ARM_PLAY_UY ${Q16(Math.sin(S.ARM_PLAY))}\n`;
  o2 += `static const struct change_f change_f[CHANGE_N] = {\n${rows.map((r) => `{${r.ox0},${r.ox1},${r.off0},${r.off1},${r.aoff},${r.dim}}`).join(",\n")}};\n`;
  o2 += `/* masking tape box (blank) and where the title goes */\n#define TAPE_BX ${TX0}\n#define TAPE_BY ${TY0}\n#define TAPE_BW ${TW}\n#define TAPE_BH ${TH}\n`;
  o2 += `#define TITLE_X ${TAPE.x0 + 3}\n#define TITLE_Y ${TAPE.y0 + 3}\n#define TITLE_W ${TAPE.x1 - TAPE.x0 - 5}\n`;
  o2 += `static const uint16_t ink565 = 0x${rgb565(P.unpack(P.col(INK))).toString(16)};\n`;
  o2 += `static const uint16_t tape565[TAPE_BW * TAPE_BH] = {\n${wrap(hex(tapePx, 4))}};\n`;
  o2 += `/* pixel font: code point, width, rows (bit i = column i from the left); 6 rows, the 6th for final letters */\n`;
  o2 += `#define GLYPH_N ${glyphs.length}\nstatic const struct { uint16_t cp; uint8_t w; uint8_t rows[6]; } glyphs[GLYPH_N] = {\n`;
  o2 += glyphs.map((g) => `{${g.cp},${g.w},{${[...g.rows, 0, 0].slice(0, 6)}}}`).join(",\n") + `};\n`;
  o2 += `/* title scroll-back curve (ease in-out), 25 steps, 1/65536 */\nstatic const uint32_t ease_io25[26] = {${Array.from({ length: 26 }, (_, k) => Math.round(P.ease.io(k / 25) * 65536))}};\n`;
  o2 += `#define TITLE_HOLD 50\n#define TITLE_BACK 25\n#define WIPE_MAX 11\n#define WIPE_GAP 6\n`;
  fs.writeFileSync(path.join(__dirname, "..", "plugin", "turntable_song.h"), o2);
  for (const f of [3, 8, 12, 13, 18, 27, 33]) {
    const o = CH.change(f, +1, LABELS[0], LABELS[1], 0);
    save(`change_${f}`, Array.isArray(o.rec) ? { ...o, rec: o.rec[1], rec2: o.rec[0] } : o);
  }
  for (const [n, t] of [["tape_a", { text: "ביט בדיקה", shown: 999, scroll: 0 }], ["tape_b", { text: "נסיעה באמצע הלילה", shown: 12, scroll: 9 }], ["tape_c", { text: "AB 12 גץ", shown: 999, scroll: 0 }]])
    save(n, { arm: { ang: S.ARM_REST, lift: 0 }, tape: t });
  console.log("change", rows.length, "glyphs", glyphs.length, "tape box", TW, TH);
}
