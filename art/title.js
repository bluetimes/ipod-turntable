// Song title on a strip of masking tape (top right of the wood).
// When the needle touches, the title is typed letter by letter; a long title pushes the
// text left like a typewriter carriage, holds, then slides back and parks at its start.
// On a song change the old title is wiped backwards and the new one typed.
"use strict";
const fs = require("fs"), path = require("path");
const S = require("./scene.js");
const { P, HOME, TAU, ARM_PLAY, TAPE, CARD, HF, SL, frame } = S;

const FPS = 25, REV = (100 / 3 / 60) / FPS;
const WIN = TAPE.x1 - TAPE.x0 - 5;                 // visible text width in px
const wOf = (s) => HF.width(s);

// timeline of tape states, one per frame
function typeIn(text, out) {
  for (let n = 1; n <= text.length; n++) for (let k = 0; k < 2; k++)
    out.push({ text, shown: n, scroll: Math.max(0, wOf([...text].slice(0, n).join("")) - WIN) });
  const end = Math.max(0, wOf(text) - WIN);
  for (let k = 0; k < 50; k++) out.push({ text, shown: text.length, scroll: end });        // hold 2 s
  for (let k = 1; k <= 25 && end; k++) out.push({ text, shown: text.length, scroll: Math.round(end * (1 - P.ease.io(k / 25))) });
  for (let k = 0; k < 30; k++) out.push({ text, shown: text.length, scroll: 0 });
}
function wipe(text, out) {
  for (let n = Math.min(text.length, 11); n >= 0; n--) out.push({ text, shown: n, scroll: 0 });
  for (let k = 0; k < 6; k++) out.push({ text: "", shown: 0, scroll: 0 });
}
const tl = [];
for (let k = 0; k < 12; k++) tl.push({ text: "", shown: 0 });
typeIn("נסיעה באמצע הלילה", tl);
wipe("נסיעה באמצע הלילה", tl);
typeIn("שבת בבוקר", tl);

const frames = []; let a = 0;
for (const t of tl) {
  frames.push(frame({ rec: { x: HOME.x, y: HOME.y, a }, arm: { ang: ARM_PLAY, lift: 0 }, tape: t }));
  a += REV * TAU;
}
fs.writeFileSync(path.join(__dirname, "title.gif"), P.gif(frames, { delay: 1000 / FPS, scale: 2 }));

// idea 2: index card
const cardF = []; let a2 = 0;
const songs = [["נסיעה באמצע הלילה", "הינשופים"], ["שבת בבוקר", "הינשופים"]];
for (const [title, artist] of songs) {
  const ys = [];
  for (let k = 0; k < 10; k++) ys.push(null);
  for (let k = 1; k <= 10; k++) ys.push(132 - (132 - CARD.yUp) * P.ease.out(k / 10));
  for (let k = 0; k < 75; k++) ys.push(CARD.yUp);
  for (let k = 1; k <= 10; k++) ys.push(CARD.yUp + (134 - CARD.yUp) * P.ease.in(k / 10));
  for (let k = 0; k < 15; k++) ys.push(null);
  for (const y of ys) { cardF.push(frame({ rec: { x: HOME.x, y: HOME.y, a: a2 }, arm: { ang: ARM_PLAY, lift: 0 }, card: y == null ? null : { y, title, artist } })); a2 += REV * TAU; }
}
fs.writeFileSync(path.join(__dirname, "card.gif"), P.gif(cardF, { delay: 1000 / FPS, scale: 2 }));
// sheet: sleeve with title + artist, tape close-ups, one full frame at 1x
const sleeve = frame({ arm: { ang: S.ARM_REST, lift: 0 }, sleeve: { x: 54, y: 7, title: "נסיעה באמצע הלילה", artist: "הינשופים" } });
const crop = (b) => P.crop(b, 112, 0, 64, 24);
const pick = [8, 20, 34, 60, 120, 160];
P.save(P.sheet([
  { buf: sleeve, label: "sleeve", scale: 2 },
  { buf: frames[100], label: "tape 1x", scale: 1 },
  { buf: cardF[40], label: "card", scale: 2 }, { buf: cardF[40], label: "card 1x", scale: 1 },
  ...pick.map((i) => ({ buf: crop(frames[i]), label: String(i), scale: 5 })),
], { cols: 4 }), path.join(__dirname, "title_keys.png"));
console.log("frames", frames.length, "window px", WIN, "chars", Math.floor((WIN + 1) / 4));
