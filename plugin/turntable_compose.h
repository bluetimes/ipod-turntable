/* turntable_compose.h — draws one frame of the opening / closing animation from
   parts, in the same order as art/scene.js frame(): deck, sleeve shadow, record
   shadow, record, dust, brush, arm shadow, arm, sleeve, then the light.
   Integer math only. License: GPL-2.0-or-later. */
#ifndef TURNTABLE_COMPOSE_H
#define TURNTABLE_COMPOSE_H
#include <stdint.h>
#include <string.h>
#ifndef TT_MEMCPY
#define TT_MEMCPY memcpy
#endif
#include "turntable_draw.h"
#include "turntable_anim.h"
#include "turntable_song.h"

static int tt_find(const uint16_t *pal, int n, uint16_t c)
{
    for (int i = 0; i < n; i++) if (pal[i] == c) return i;
    return -1;
}
/* shadow on wood or felt (scene.js shadowOnWood) */
static inline void tt_shadow_wood(uint16_t *px)
{
    int i = tt_find(wood565, 6, *px);
    if (i > 0) { *px = wood565[i > 2 ? i - 2 : 0]; return; }
    i = tt_find(mat565, 4, *px);
    if (i > 0) *px = mat565[0];
}
/* the arm's shadow also falls on the vinyl */
static inline void tt_shadow_any(uint16_t *px)
{
    int i = tt_find(vinyl565, 6, *px);
    if (i > 0) { *px = vinyl565[0]; return; }
    tt_shadow_wood(px);
}

/* sin / cos of a 2^24-per-turn angle, Q14, interpolated */
static int32_t tt_sin24(uint32_t a)
{
    a &= 0xffffff;
    int i = a >> 14, f = a & 0x3fff;
    int32_t s0 = sin1024[i], s1 = sin1024[(i + 1) & 1023];
    return s0 + (((s1 - s0) * f) >> 14);
}
static int32_t tt_cos24(uint32_t a) { return tt_sin24(a + (1 << 22)); }

/* arm parts in arm space. t10, d10: 10x distance along / across the arm, Q17 */
#define Q10(v) ((int32_t)(v) * 131072)
static int tt_arm_color(int32_t t10, int32_t d10, uint16_t *c)
{
    int32_t ad = d10 < 0 ? -d10 : d10;
    int hit = 0;
    if (t10 < Q10(-40) && t10 > Q10(-130) && ad < Q10(40)) {               /* weight */
        *c = (ad > Q10(30) || t10 < Q10(-120)) ? metal565[0] : d10 < Q10(-10) ? metal565[3]
             : d10 < Q10(15) ? metal565[2] : metal565[1];
        hit = 1;
    }
    if (t10 > Q10(40) && t10 < Q10((ARM_L - 8) * 10) && ad < Q10(13)) {    /* tube */
        *c = d10 < Q10(-3) ? metal565[4] : metal565[2];
        hit = 1;
    }
    if (t10 >= Q10((ARM_L - 9) * 10) && t10 <= Q10((ARM_L + 1) * 10) && d10 > Q10(-30) && d10 < Q10(30)) {
        *c = (ad > Q10(22) || t10 > Q10(ARM_L * 10)) ? metal565[0] : d10 < 0 ? metal565[2] : metal565[1];
        hit = 1;                                                            /* head */
    } else if (t10 > Q10((ARM_L - 6) * 10) && t10 < Q10((ARM_L - 1) * 10) && d10 >= Q10(30) && d10 < Q10(70)) {
        int32_t e = t10 - Q10(ARM_L * 10 - 35);
        if ((e < 0 ? -e : e) < Q10(10)) { *c = metal565[3]; hit = 1; }    /* lift tab */
    }
    return hit;
}
static inline void tt_arm_local(int x, int y, int32_t ux, int32_t uy, int32_t *t10, int32_t *d10)
{
    int32_t px = 2 * x + 1 - PIV_X2, py = 2 * y + 1 - PIV_Y2;   /* half pixels */
    *t10 = 10 * (px * ux + py * uy);                             /* half px * Q16 = Q17 */
    *d10 = 10 * (-px * uy + py * ux);
}

static void tt_arm(uint16_t *fb, int32_t ux, int32_t uy, int off)
{
    /* box around the arm, from its four corners */
    int x0 = GFX_W, y0 = GFX_H, x1 = 0, y1 = 0;
    static const int8_t ct[2] = { -14, ARM_L + 2 }, cd[2] = { -8, 8 };
    for (int i = 0; i < 2; i++) for (int j = 0; j < 2; j++) {
        int32_t x = PIV_X2 / 2 + ((ct[i] * ux - cd[j] * uy) >> 16);
        int32_t y = PIV_Y2 / 2 + ((ct[i] * uy + cd[j] * ux) >> 16);
        if (x < x0) x0 = x;
        if (x > x1) x1 = x;
        if (y < y0) y0 = y;
        if (y > y1) y1 = y;
    }
    x0 -= 2; y0 -= 2; x1 += 2 + off; y1 += 2 + off;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > GFX_W - 1) x1 = GFX_W - 1;
    if (y1 > GFX_H - 1) y1 = GFX_H - 1;
    uint16_t c;
    int32_t t, d;
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {     /* shadow */
        tt_arm_local(x - off, y - off, ux, uy, &t, &d);
        if (tt_arm_color(t, d, &c)) tt_shadow_any(&fb[y * GFX_W + x]);
    }
    for (int y = PIV_Y2 / 2 - 10; y <= PIV_Y2 / 2 + 10; y++)           /* the pivot, over a record */
        for (int x = PIV_X2 / 2 - 10; x <= PIV_X2 / 2 + 10; x++) {
            int32_t dx = 2 * x + 1 - PIV_X2, dy = 2 * y + 1 - PIV_Y2;
            if (dx * dx + dy * dy < 4 * 81 && x >= 0 && x < GFX_W && y >= 0 && y < GFX_H)
                fb[y * GFX_W + x] = deck565[y * GFX_W + x];
        }
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {     /* arm */
        tt_arm_local(x, y, ux, uy, &t, &d);
        if (tt_arm_color(t, d, &c)) fb[y * GFX_W + x] = c;
    }
}

static void tt_brush(uint16_t *fb, int32_t bx, int32_t by)
{
    int x0 = BRUSH_X0 + (bx >> 16) - 1, x1 = BRUSH_X1 + (bx >> 16) + 1;
    int y0 = BRUSH_Y0 + (by >> 16) - 1, y1 = BRUSH_Y1 + (by >> 16) + 1;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > GFX_W - 1) x1 = GFX_W - 1;
    if (y1 > GFX_H - 1) y1 = GFX_H - 1;
    for (int y = y0; y <= y1; y++) for (int x = x0; x <= x1; x++) {
        int64_t px = (int64_t)(2 * x + 1 - REC_CX2) * 32768 - bx;      /* Q16 */
        int64_t py = (int64_t)(2 * y + 1 - REC_CY2) * 32768 - by;
        int64_t t = (px * BRUSH_UX + py * BRUSH_UY) * 10 >> 16;         /* 10x, Q16 */
        int64_t d = (-px * BRUSH_UY + py * BRUSH_UX) * 10 >> 16;
        int64_t ad = d < 0 ? -d : d;
        const int64_t Q = 65536;
        int c = -1;
        if (t > 240 * Q && t < 540 * Q && ad < 50 * Q) {               /* pad */
            c = ad > 40 * Q ? 0 : d < -20 * Q ? 4 : 3;
            if (ad <= 20 * Q && t > 260 * Q && t < 520 * Q) c = d < 0 ? 12 : 11;
            if (t < 250 * Q || t > 530 * Q) c = 0;
        } else if (t >= 540 * Q && t < 800 * Q && ad < 16 * Q) {        /* handle */
            c = ad > 10 * Q ? 0 : d < 0 ? 5 : 3;
        }
        if (c >= 10) fb[y * GFX_W + x] = velvet565[c - 10];
        else if (c >= 0) fb[y * GFX_W + x] = wood565[c];
    }
}

/* the record (with its shadow and dust) moved by rox,roy; sh: shadow offset */
static void tt_record(uint16_t *fb, int rox, int roy, int sh, uint32_t spin24, int32_t shine, const uint8_t *dust)
{
    {
        for (int n = 0; n < REC_N; n++) {             /* record shadow */
            int x = rec_px[n].pos % GFX_W + rox + sh, y = rec_px[n].pos / GFX_W + roy + sh;
            if (x >= 0 && x < GFX_W && y >= 0 && y < GFX_H) tt_shadow_wood(&fb[y * GFX_W + x]);
        }
        uint16_t a16 = (uint16_t)((spin24 + 128) >> 8);
        int32_t ca = tt_cos(a16), sa = tt_sin(a16);
        for (int n = 0; n < REC_N; n++) {             /* record */
            const struct rec_px *p = &rec_px[n];
            int x = p->pos % GFX_W + rox, y = p->pos / GFX_W + roy;
            if (x >= 0 && x < GFX_W && y >= 0 && y < GFX_H)
                fb[y * GFX_W + x] = tt_rec_color(p, a16, ca, sa, shine);
        }
        if (dust) for (int k = 0; k < N_SPECK; k++) {
            if (!dust[k]) continue;
            uint32_t a = specks[k].a + spin24;
            int32_t vx = tt_cos24(a) * specks[k].r, vy = tt_sin24(a) * specks[k].r;  /* Q22 */
            int x = (REC_CX2 - 1) / 2 + rox + ((vx + (1 << 21)) >> 22);
            int y = (REC_CY2 - 1) / 2 + roy + ((vy + (1 << 21)) >> 22);
            if (y < 0 || y >= GFX_H) continue;
            if (x >= 0 && x < GFX_W) fb[y * GFX_W + x] = dust565[specks[k].big];
            if (specks[k].big && x + 1 >= 0 && x + 1 < GFX_W) fb[y * GFX_W + x + 1] = dust565[0];
        }
    }
}

/* the speed knob as it is now (NULL: the one in the deck). It sits on the deck,
   so it goes under the record, the arm and the sleeve */
static const uint16_t *tt_knob_px;
static void tt_put_knob(uint16_t *fb)
{
    if (!tt_knob_px) return;
    for (int y = 0; y < KNOB_H; y++)
        for (int x = 0; x < KNOB_W; x++)
            fb[(KNOB_Y + y) * GFX_W + KNOB_X + x] = tt_knob_px[y * KNOB_W + x];
}

/* one frame. spin24: record angle (2^24 = one turn). dust: one flag per speck
   (1 = still on the record), or NULL for a clean record */
static void tt_compose(uint16_t *fb, const struct anim_f *F, uint32_t spin24, const uint8_t *dust)
{
    TT_MEMCPY(fb, deck565, GFX_W * GFX_H * 2);
    tt_put_knob(fb);
    if (F->sx != ANIM_NONE) {                         /* sleeve shadow */
        for (int y = F->sy + 4; y < F->sy + 4 + SLEEVE_N; y++) {
            if (y < 0 || y >= GFX_H) continue;
            for (int x = F->sx + 4; x < F->sx + 4 + SLEEVE_N; x++)
                if (x >= 0 && x < GFX_W) tt_shadow_wood(&fb[y * GFX_W + x]);
        }
    }
    if (F->rec) tt_record(fb, F->rox, F->roy, F->roff, spin24, F->shine, dust);
    if (F->brush) tt_brush(fb, F->bx, F->by);
    tt_arm(fb, F->aux, F->auy, F->aoff);
    if (F->sx != ANIM_NONE) {                         /* sleeve */
        for (int ly = 0; ly < SLEEVE_N; ly++) {
            int y = F->sy + ly;
            if (y < 0 || y >= GFX_H) continue;
            for (int lx = 0; lx < SLEEVE_N; lx++) {
                int x = F->sx + lx, i = sleeve_idx[ly * SLEEVE_N + lx];
                if (i && x >= 0 && x < GFX_W) fb[y * GFX_W + x] = sleeve_pal[i];
            }
        }
    }
}

/* one frame of a song change (change.js). dir: +1 forward, -1 back (mirrored).
   lab0: the leaving record's label, lab1: the arriving one's */
static void tt_compose_change(uint16_t *fb, const struct change_f *C, int dir, uint32_t spin24,
                              const uint16_t *lab0, const uint16_t *lab1,
                              const uint16_t *art0, const uint16_t *art1)
{
    TT_MEMCPY(fb, deck565, GFX_W * GFX_H * 2);
    tt_put_knob(fb);
    if (C->ox0 != ANIM_NONE) { tt_lab = lab0; tt_art = art0; tt_record(fb, dir * C->ox0, 0, C->off0, spin24, -1, NULL); }
    if (C->ox1 != ANIM_NONE) { tt_lab = lab1; tt_art = art1; tt_record(fb, dir * C->ox1, 0, C->off1, spin24, -1, NULL); }
    tt_arm(fb, ARM_PLAY_UX, ARM_PLAY_UY, C->aoff);
}

/* ---- the title on the masking tape (title.js, hfont.js) ---- */
static int tt_glyph(uint32_t cp)
{
    if (cp >= 'a' && cp <= 'z') cp -= 32;
    for (int i = 0; i < GLYPH_N; i++) if (glyphs[i].cp == cp) return i;
    for (int i = 0; i < GLYPH_N; i++) if (glyphs[i].cp == ' ') return i;
    return 0;
}
/* width in px of the first n letters */
static int tt_text_w(const uint32_t *cp, int n)
{
    int w = -1;
    for (int i = 0; i < n; i++) w += glyphs[tt_glyph(cp[i])].w + 1;
    return w < 0 ? 0 : w;
}
/* 1 = right to left (Hebrew), 2 = left to right (Latin letters, digits), 0 = neither */
#define TT_RTL 1
#define TT_LTR 2
static inline int tt_dir(uint32_t c)
{
    if (c >= 0x590 && c <= 0x5ff) return TT_RTL;
    if ((c >= '0' && c <= '9') || (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')
        || (c >= 0xc0 && c < 0x590)) return TT_LTR;
    return 0;
}
static int tt_base(const uint32_t *cp, int n)
{
    for (int i = 0; i < n; i++) if (tt_dir(cp[i])) return tt_dir(cp[i]);
    return TT_RTL;
}

/* blank tape (only right of x = edge; left of it the bare deck), then the first
   `shown` letters, right to left, pushed right by `scroll` px */
static void tt_tape(uint16_t *fb, int edge, const uint32_t *cp, int n, int shown, int scroll)
{
    for (int y = 0; y < TAPE_BH; y++)
        for (int x = 0; x < TAPE_BW; x++) {
            int p = (TAPE_BY + y) * GFX_W + TAPE_BX + x;
            fb[p] = TAPE_BX + x >= edge ? tape565[y * TAPE_BW + x] : deck565[p];
        }
    if (shown > n) shown = n;
    /* the title's direction comes from its first strong letter (Hebrew: from the
       right; English: from the left). A run of the other direction inside it is
       turned around, so "שיר של Daft Punk 2" and "Daft Punk" both read right. */
    int base = tt_base(cp, n), other = 3 - base;
    int cx = base == TT_RTL ? TITLE_W + scroll : -scroll;
    for (int i = 0; i < shown; ) {
        int j = i + 1;
        if (tt_dir(cp[i]) == other)
            while (j < shown) {
                int d = tt_dir(cp[j]);
                if (d == other) { j++; continue; }
                if (d) break;
                int k = j;                           /* spaces count only between two */
                while (k < shown && !tt_dir(cp[k])) k++;
                if (k < shown && tt_dir(cp[k]) == other) j = k + 1; else break;
            }
        int flip = tt_dir(cp[i]) == other;
        for (int m = 0; m < j - i; m++) {
            int g = tt_glyph(cp[flip ? j - 1 - m : i + m]), w = glyphs[g].w;
            if (base == TT_RTL) cx -= w;
            for (int ry = 0; ry < 6; ry++)
                for (int rx = 0; rx < w; rx++) {
                    int x = cx + rx;
                    if (!(glyphs[g].rows[ry] >> rx & 1) || x < 0 || x >= TITLE_W) continue;
                    if (TITLE_X + x >= edge) fb[(TITLE_Y + ry) * GFX_W + TITLE_X + x] = ink565;
                }
            cx += base == TT_RTL ? -1 : w + 1;
        }
        i = j;
    }
}
/* typewriter: t frames after the needle touched. Gives letters shown and scroll */
static void tt_type_at(const uint32_t *cp, int n, int t, int *shown, int *scroll)
{
    int end = tt_text_w(cp, n) - TITLE_W;
    if (end < 0) end = 0;
    if (t < 2 * n) {
        *shown = t / 2 + 1;
        int s = tt_text_w(cp, *shown) - TITLE_W;
        *scroll = s > 0 ? s : 0;
        return;
    }
    *shown = n;
    t -= 2 * n;
    if (t < TITLE_HOLD) { *scroll = end; return; }
    t -= TITLE_HOLD;
    if (end && t < TITLE_BACK) {
        *scroll = (int)(((int64_t)end * (65536 - ease_io25[t + 1]) + 32768) >> 16);
        return;
    }
    *scroll = 0;
}
/* wiping the old title: t frames into the change */
static int tt_wipe_at(int n, int t)
{
    int m = n < WIPE_MAX ? n : WIPE_MAX;
    return t <= m ? m - t : 0;
}

/* UTF-8 to code points; returns how many */
static int tt_utf8(const char *s, uint32_t *out, int max)
{
    int n = 0;
    const unsigned char *p = (const unsigned char *)s;
    while (*p && n < max) {
        uint32_t c = *p++;
        int more = c >= 0xf0 ? 3 : c >= 0xe0 ? 2 : c >= 0xc0 ? 1 : 0;
        if (more) c &= 0x3f >> more;
        while (more-- && (*p & 0xc0) == 0x80) c = (c << 6) | (*p++ & 0x3f);
        out[n++] = c;
    }
    return n;
}

/* the room light (the design dims the screen before the needle drops) */
static void tt_dim(uint16_t *fb, int k)
{
    if (k >= 256) return;
    for (int i = 0; i < GFX_W * GFX_H; i++) {
        uint16_t c = fb[i];
        int r = (c >> 11) * k >> 8, g = ((c >> 5) & 63) * k >> 8, b = (c & 31) * k >> 8;
        fb[i] = (uint16_t)((r << 11) | (g << 5) | b);
    }
}

/* which specks are still on the record during the opening (intro.js):
   a speck goes once it has passed under the brush AND loading has reached its rank */
static void tt_intro_dust(uint8_t *dust, int f, int clean0, int load, int brush_out,
                          uint32_t spin_f, uint32_t spin_clean0)
{
    int cf = f - clean0;
    for (int k = 0; k < N_SPECK; k++) {
        int gone;
        if (f >= brush_out) gone = 1;
        else if (cf <= 0) gone = 0;
        else {
            uint32_t need = (BRUSH24 - specks[k].a - spin_clean0) & 0xffffff;
            int turned = (spin_f - spin_clean0) >= need;
            gone = turned && (int64_t)specks[k].rank * load <= (int64_t)cf * 65536;
        }
        dust[k] = !gone;
    }
}
#endif
