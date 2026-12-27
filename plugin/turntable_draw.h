/* turntable_draw.h — draws the turning record into a 176x132 RGB565 buffer.
   Integer math only. License: GPL-2.0-or-later. */
#ifndef TURNTABLE_DRAW_H
#define TURNTABLE_DRAW_H
#include <stdint.h>
#include "turntable_gfx.h"

static inline int32_t tt_sin(uint16_t a) { return sin1024[a >> 6]; }
static inline int32_t tt_cos(uint16_t a) { return sin1024[((a >> 6) + 256) & 1023]; }

/* colour of one record pixel at record angle a16; shine = glint angle or -1 */
/* the label ramp of the record being drawn (label565[song], or the red one) */
static const uint16_t *tt_lab;
/* the song's album cover, ART_N x ART_N RGB565, drawn on the label and turning
   with it; NULL: the painted label */
#define ART_N 36
static const uint16_t *tt_art;
/* the cover at half-pixel offset dx, dy from the middle of the record */
static inline uint16_t tt_art_px(int32_t dx, int32_t dy, int32_t ca, int32_t sa)
{
    int x = (((dx * ca + dy * sa) / 2 + ART_N / 2 * 16384)) >> 14;
    int y = (((-dx * sa + dy * ca) / 2 + ART_N / 2 * 16384)) >> 14;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    if (x > ART_N - 1) x = ART_N - 1;
    if (y > ART_N - 1) y = ART_N - 1;
    return tt_art[y * ART_N + x];
}
static inline uint16_t tt_rec_color(const struct rec_px *p, uint16_t a16,
                                    int32_t ca, int32_t sa, int32_t shine)
{
    int kind = p->kind & 3;
    if (kind == 2) {
        int idx = p->idx;
        for (int k = 0, m = p->mask; m; k++, m >>= 1)
            if ((m & 1) && (uint16_t)(p->ang - a16 - scuff_t[k]) < scuff_len[k]) {
                idx += scuff_up[k];
                if (idx > 5) idx = 5;
            }
        if (shine >= 0 && (p->kind & 4)) {
            int16_t d = (int16_t)(p->ang - (uint16_t)shine);
            int ad = d < 0 ? -d : d;
            if (ad <= 2294) idx = 5;                  /* 0.22 rad */
            else if (ad <= 4172 && idx < 4) idx = 4;  /* 0.4 rad */
        }
        return vinyl565[idx];
    }
    if (kind == 1) {
        /* label marks: a cream bar and a dot that turn with the record */
        uint16_t c = tt_lab[p->idx];
        int32_t dx = 2 * (p->pos % GFX_W) + 1 - REC_CX2;   /* half pixels */
        int32_t dy = 2 * (p->pos / GFX_W) + 1 - REC_CY2;
        if (tt_art) return tt_art_px(dx, dy, ca, sa);
        int32_t u = (dx * ca + dy * sa) / 2;               /* Q14 pixels */
        int32_t v = (-dx * sa + dy * ca) / 2;
        int32_t av = v < 0 ? -v : v;
        if (av < 21299 && u > 6 * 16384 && u < 13 * 16384) c = cream565;   /* |v| < 1.3 */
        int64_t du = u + 10 * 16384;
        if (du * du + (int64_t)v * v < (int64_t)32113 * 16384) c = cream565; /* r < 1.4 */
        return c;
    }
    if (kind == 3) {
        if (tt_art) {                                      /* the cover's edge, in shade */
            uint16_t c = tt_art_px(2 * (p->pos % GFX_W) + 1 - REC_CX2,
                                   2 * (p->pos / GFX_W) + 1 - REC_CY2, ca, sa);
            return (c >> 1) & 0x7bef;
        }
        return tt_lab[p->idx];
    }
    return p->col;
}

/* play screen: fb already holds gfx_bg; pixels under the arm are left alone */
static void tt_draw_record(uint16_t *fb, uint16_t a16)
{
    int32_t ca = tt_cos(a16), sa = tt_sin(a16);           /* Q14 */
    for (int n = 0; n < REC_N; n++) {
        const struct rec_px *p = &rec_px[n];
        if (p->kind & 8) continue;
        fb[p->pos] = tt_rec_color(p, a16, ca, sa, -1);
    }
}
#endif
