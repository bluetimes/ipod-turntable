// Codixel helpers for iPods with Rockbox.
//   require("ipod.js")(P)            iPod mini: 138x110 screen, 2-bit, 4 grays (default)
//   require("ipod.js")(P, "nano2g")  iPod nano 2G: 176x132 screen, 16-bit color, RGB565
//
// Mini:
// Usage (Node):
//   const P = require("<skill>/core/pixel.js");
//   const I = require("<skill>/ipod/ipod.js")(P);
//   const g = I.toIpod(buf, { dither: true });   // only the 4 screen grays
//   I.check(g);                                  // throws if a 5th color or see-through pixel slipped in
//   P.save(I.preview(g, { x: 21, y: 7 }), "preview.png");  // on a real-size screen, LCD tint, x3
//   I.saveBmp(g, "apps/plugins/bitmaps/native", "turntable_record");  // -> turntable_record.96x96x2.bmp
"use strict";
const fs = require("fs");
const path = require("path");

const mini = (P) => {
  const W = 138, H = 110;
  const GRAYS = [[0, 0, 0], [85, 85, 85], [170, 170, 170], [255, 255, 255]];
  // what the four levels roughly look like on the mini's blue-gray LCD (preview only)
  const LCD = [[38, 46, 52], [88, 102, 108], [142, 158, 160], [196, 210, 206]];
  const NAMES = ["LCD_BLACK", "LCD_DARKGRAY", "LCD_LIGHTGRAY", "LCD_WHITE"];

  const luma = (c) => 0.299 * c[0] + 0.587 * c[1] + 0.114 * c[2];

  // to grayscale, optional contrast, then onto the 4 levels; see-through pixels get `bg`
  function toIpod(buf, opt = {}) {
    const { dither = true, contrast = 1, bg = 3 } = opt;
    const g = new P.Buf(buf.w, buf.h);
    for (let i = 0; i < buf.px.length; i++) {
      const c = buf.px[i];
      if (!(c >>> 24)) { g.px[i] = P.col(GRAYS[bg]); continue; }
      let v = luma(P.unpack(c));
      v = Math.max(0, Math.min(255, (v - 128) * contrast + 128));
      g.px[i] = P.col([v, v, v]);
    }
    return P.quantize(g, 4, { palette: GRAYS, dither }).buf;
  }

  // level index 0..3 of every pixel (0 = black)
  function levels(buf) {
    const out = new Uint8Array(buf.w * buf.h);
    for (let i = 0; i < buf.px.length; i++) {
      const c = buf.px[i];
      if (!(c >>> 24)) throw new Error(`see-through pixel at ${i % buf.w},${(i / buf.w) | 0}: the mini has no transparency`);
      const [r, g, b] = P.unpack(c);
      const k = GRAYS.findIndex((q) => q[0] === r && q[1] === g && q[2] === b);
      if (k < 0) throw new Error(`color ${r},${g},${b} at ${i % buf.w},${(i / buf.w) | 0} is not one of the 4 grays`);
      out[i] = k;
    }
    return out;
  }

  function check(buf, { maxW = W, maxH = H } = {}) {
    if (buf.w > maxW || buf.h > maxH) throw new Error(`${buf.w}x${buf.h} is bigger than the screen (${maxW}x${maxH})`);
    const lv = levels(buf), n = [0, 0, 0, 0];
    lv.forEach((k) => n[k]++);
    return NAMES.map((name, k) => ({ name, share: +(n[k] / lv.length).toFixed(3) }));
  }

  // the sprite placed on a full 138x110 screen, in LCD tint, scaled up
  function preview(sprites, opt = {}) {
    const { scale = 3, bg = 3 } = opt;
    const list = Array.isArray(sprites) ? sprites : [{ buf: sprites, x: opt.x ?? 0, y: opt.y ?? 0 }];
    const scr = new Uint8Array(W * H).fill(bg);
    for (const s of list) {
      const lv = levels(s.buf);
      for (let y = 0; y < s.buf.h; y++) for (let x = 0; x < s.buf.w; x++) {
        const X = x + (s.x | 0), Y = y + (s.y | 0);
        if (X >= 0 && Y >= 0 && X < W && Y < H) scr[Y * W + X] = lv[y * s.buf.w + x];
      }
    }
    const out = new P.Buf(W, H);
    for (let i = 0; i < scr.length; i++) out.px[i] = P.col(LCD[scr[i]]);
    return out.scaled(scale);
  }

  // 24-bit BMP named the Rockbox way: <name>.<W>x<H>x2.bmp
  function saveBmp(buf, dir, name) {
    const lv = levels(buf), w = buf.w, h = buf.h, row = (w * 3 + 3) & ~3, size = 54 + row * h;
    const b = Buffer.alloc(size);
    b.write("BM", 0); b.writeUInt32LE(size, 2); b.writeUInt32LE(54, 10);
    b.writeUInt32LE(40, 14); b.writeInt32LE(w, 18); b.writeInt32LE(h, 22);
    b.writeUInt16LE(1, 26); b.writeUInt16LE(24, 28); b.writeUInt32LE(row * h, 34);
    for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
      const v = GRAYS[lv[(h - 1 - y) * w + x]][0], o = 54 + y * row + x * 3;
      b[o] = b[o + 1] = b[o + 2] = v;
    }
    fs.mkdirSync(dir, { recursive: true });
    const file = path.join(dir, `${name}.${w}x${h}x2.bmp`);
    fs.writeFileSync(file, b);
    return file;
  }

  return { W, H, GRAYS, LCD, NAMES, toIpod, levels, check, preview, saveBmp };
};

// ---------------------------------------------------------------- nano 2G
//   const N = require("<skill>/ipod/ipod.js")(P, "nano2g");
//   const g = N.toIpod(buf);          // every color snapped to RGB565, clear pixels stay clear
//   N.check(g);                       // -> { colors, clear, bytes }, throws on a bad pixel
//   P.save(N.preview(g, { x: 8, y: 10, scale: 1 }), "preview_1x.png");
//   N.saveBmp(g, "apps/plugins/bitmaps/native", "turntable_record");  // -> turntable_record.112x112x16.bmp
const nano2g = (P) => {
  const W = 176, H = 132;
  // lcd.h: TRANSPARENT_COLOR is not drawn, REPLACEWITHFG_COLOR is drawn in the foreground color.
  // Both only matter in lcd_bitmap_transparent, so only sprites with clear pixels must avoid them.
  const TRANSPARENT = [255, 0, 255], REPLACEWITHFG = [0, 255, 255];
  const same = (a, b) => a[0] === b[0] && a[1] === b[1] && a[2] === b[2];

  // 8-bit channel -> n bits -> back to 8 bits, so the preview shows what the screen can show
  const chan = (v, n) => { const q = v >> (8 - n); return (q << (8 - n)) | (q >> (2 * n - 8)); };
  const snap = ([r, g, b]) => [chan(r, 5), chan(g, 6), chan(b, 5)];

  // onto RGB565; clear pixels stay clear unless `bg` is a color. `colors` also cuts the palette.
  function toIpod(buf, opt = {}) {
    const { bg = null, colors = 0, dither = true } = opt;
    const src = colors ? P.quantize(buf, colors, { dither }).buf : buf;
    const out = new P.Buf(src.w, src.h);
    for (let i = 0; i < src.px.length; i++) {
      const c = src.px[i];
      if (c >>> 24) out.px[i] = P.col(snap(P.unpack(c)));
      else out.px[i] = bg ? P.col(snap(bg)) : 0;
    }
    return out;
  }

  function check(buf, { maxW = W, maxH = H } = {}) {
    if (buf.w > maxW || buf.h > maxH) throw new Error(`${buf.w}x${buf.h} is bigger than the screen (${maxW}x${maxH})`);
    const seen = new Set(), at = (i) => `${i % buf.w},${(i / buf.w) | 0}`;
    let clear = 0, reserved = -1;
    for (let i = 0; i < buf.px.length; i++) {
      const c = buf.px[i], a = c >>> 24;
      if (!a) { clear++; continue; }
      if (a !== 255) throw new Error(`half see-through pixel at ${at(i)}: the nano only has fully clear or fully solid`);
      const q = P.unpack(c).slice(0, 3);
      if (!same(q, snap(q))) throw new Error(`color ${q} at ${at(i)} is not RGB565, run toIpod first`);
      if (reserved < 0 && (same(q, TRANSPARENT) || same(q, REPLACEWITHFG))) reserved = i;
      seen.add(c);
    }
    if (clear && reserved >= 0) throw new Error(`reserved color at ${at(reserved)}: 255,0,255 and 0,255,255 cannot be used in a sprite with clear pixels`);
    return { colors: seen.size, clear, bytes: buf.w * buf.h * 2 };
  }

  // sprites on a full 176x132 screen, scaled up. Clear pixels show what is behind them.
  // The real LCD tint is not simulated: check on the device.
  function preview(sprites, opt = {}) {
    const { scale = 3, bg = [0, 0, 0] } = opt;
    const list = Array.isArray(sprites) ? sprites : [{ buf: sprites, x: opt.x ?? 0, y: opt.y ?? 0 }];
    const out = new P.Buf(W, H);
    out.px.fill(P.col(snap(bg)));
    for (const s of list) {
      check(s.buf);
      for (let y = 0; y < s.buf.h; y++) for (let x = 0; x < s.buf.w; x++) {
        const X = x + (s.x | 0), Y = y + (s.y | 0), c = s.buf.px[y * s.buf.w + x];
        if ((c >>> 24) && X >= 0 && Y >= 0 && X < W && Y < H) out.px[Y * W + X] = c;
      }
    }
    return scale === 1 ? out : out.scaled(scale);
  }

  // 24-bit BMP named the Rockbox way: <name>.<W>x<H>x16.bmp. Rockbox packs it to RGB565 when it builds.
  function saveBmp(buf, dir, name) {
    check(buf);
    const w = buf.w, h = buf.h, row = (w * 3 + 3) & ~3, size = 54 + row * h;
    const b = Buffer.alloc(size);
    b.write("BM", 0); b.writeUInt32LE(size, 2); b.writeUInt32LE(54, 10);
    b.writeUInt32LE(40, 14); b.writeInt32LE(w, 18); b.writeInt32LE(h, 22);
    b.writeUInt16LE(1, 26); b.writeUInt16LE(24, 28); b.writeUInt32LE(row * h, 34);
    for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
      const c = buf.px[(h - 1 - y) * w + x], o = 54 + y * row + x * 3;
      const q = c >>> 24 ? P.unpack(c) : TRANSPARENT;
      b[o] = q[2]; b[o + 1] = q[1]; b[o + 2] = q[0];
    }
    fs.mkdirSync(dir, { recursive: true });
    const file = path.join(dir, `${name}.${w}x${h}x16.bmp`);
    fs.writeFileSync(file, b);
    return file;
  }

  return { W, H, TRANSPARENT, REPLACEWITHFG, snap, toIpod, check, preview, saveBmp };
};

const DEVICES = { mini, nano2g };
module.exports = (P, device = "mini") => {
  if (!DEVICES[device]) throw new Error(`unknown device "${device}", use one of: ${Object.keys(DEVICES).join(", ")}`);
  return DEVICES[device](P);
};
