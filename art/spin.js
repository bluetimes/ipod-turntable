// 16 label frames (only the label spins), GIF at 33 1/3 rpm, and a numbered frame sheet.
"use strict";
const path = require("path");
const T = require("./turntable.js");
const SK = process.env.CODIXEL || require("path").join(__dirname, "lib", "codixel");
const P = require(SK + "/core/pixel.js");
const N = require(SK + "/ipod/ipod.js")(P, "nano2g");

const FRAMES = 16;
const full = [], labels = [];
const x0 = Math.floor(T.REC.x - T.LAB) - 1, y0 = Math.floor(T.REC.y - T.LAB) - 1, S = T.LAB * 2 + 3;
for (let i = 0; i < FRAMES; i++) {
  const f = T.frame((i / FRAMES) * Math.PI * 2);   // clockwise, like a real deck seen from above
  full.push(f);
  labels.push(P.crop(f, x0, y0, S, S));
}
// bytes for the label frames on the device (RGB565)
const bytes = labels.reduce((s, b) => s + N.check(b).bytes, 0);
console.log(`label ${S}x${S}, ${FRAMES} frames, ${(bytes / 1024).toFixed(1)}KB`);

// 33 1/3 rpm = 0.555 rev/s -> 16 frames per rev -> ~112 ms per frame
const delay = Math.round(1000 / (FRAMES * (100 / 3 / 60)));
require("fs").writeFileSync(path.join(__dirname, "spin.gif"), P.gif(full, { delay, scale: 3 }));
P.save(P.sheet(labels.map((b, i) => ({ buf: b, label: String(i) })), { cols: 8, scale: 4 }), path.join(__dirname, "spin_frames.png"));
console.log("delay", delay, "ms");
