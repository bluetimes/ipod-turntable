/***************************************************************************
 * scratch_engine.h — vinyl scratch engine, integer math only (no FPU on iPod).
 *
 * How a real turntable sounds, and what this copies:
 *  - The scratch IS the song. The needle reads the groove at whatever speed
 *    the record moves: faster = higher, backwards = reversed, still = silent.
 *  - The hand moves the record to a place; the record follows the hand.
 *    Each wheel click moves the "hand" a fixed distance, and the record is
 *    pulled toward the hand with a short lag, so clicks become one smooth
 *    motion instead of steps.
 *  - A magnetic cartridge puts out voltage proportional to groove speed:
 *    a slow drag is quiet and dull, a fast one loud. So gain follows |speed|
 *    below normal speed.
 *  - When the hand lets go, the motor pulls the platter back to 33 (or 45)
 *    with limited torque (about a quarter second from standstill).
 *  - Samples are read between frames with 4-point cubic interpolation, so
 *    slow drags do not buzz, and a one-pole low-pass softens fast whips.
 *
 * The same file is built into the plugin and into a PC test harness.
 * License: GPL-2.0-or-later.
 ****************************************************************************/
#ifndef SCRATCH_ENGINE_H
#define SCRATCH_ENGINE_H
#include <stdint.h>
#include <stdbool.h>

#define SE_ONE        65536            /* speed 1.0 in Q16 */
#define SE_BLOCK      32               /* control rate: every 32 samples (0.7 ms) */
#define SE_MAXV       (8 * SE_ONE)     /* never faster than 8x */

struct scratch {
    const int16_t *src;   /* mono song slice */
    int32_t len;          /* frames */
    int64_t pos;          /* Q16 frames */
    int32_t vel;          /* Q16, current platter speed */
    int64_t hand;         /* Q16 frames, where the hand holds the record */
    bool    touch;        /* hand on the record */
    int32_t lag;          /* samples the record lags behind the hand */
    int32_t motor;        /* Q16 target speed of the motor (0 = stopped) */
    int32_t lp;           /* low-pass state */
    bool    loop;         /* true: a loop (wraps); false: a song with two ends */
    int32_t avail;        /* song: frames there so far (it can grow while decoding) */
    bool    at_end;       /* song: the needle is past the last frame */
};

static inline void se_init(struct scratch *s, const int16_t *src, int32_t len)
{
    s->src = src; s->len = len;
    s->pos = 0; s->vel = 0; s->hand = 0; s->touch = false;
    s->lag = 44100 / 25; s->motor = SE_ONE; s->lp = 0;
    s->loop = true; s->avail = len; s->at_end = false;
}

/* hand grabs the record where it is now */
static inline void se_grab(struct scratch *s)
{
    if (!s->touch) { s->hand = s->pos; s->touch = true; }
}

/* move the hand by `frames` (negative = backwards); `gap` is the time since
   the previous click in samples, so the record moves smoothly between clicks */
static inline void se_move(struct scratch *s, int32_t frames, int32_t gap)
{
    se_grab(s);
    s->hand += (int64_t)frames << 16;
    if (gap < 44100 / 170) gap = 44100 / 170;   /* 6 ms .. 120 ms */
    if (gap > 44100 / 8)  gap = 44100 / 8;
    s->lag = gap;
}

static inline void se_release(struct scratch *s) { s->touch = false; }

/* The nano's wheel read directly (rb->wheel_status): `pos` is where the thumb
   is, 0..95 clockwise, or -1 with no thumb. Call once for every `n` samples
   rendered. A thumb that rests holds the record still (silence), like a hand
   on vinyl; lifting it lets the motor take the record again. The wheel drops
   contact for a moment while turning, so it lets go only after 40 ms. */
#define SE_WHEEL_STEPS 96
struct se_wheel { int32_t last, off, gap; };
static inline void se_wheel_init(struct se_wheel *w) { w->last = -1; w->off = 0; w->gap = 0; }
static inline void se_wheel(struct scratch *s, struct se_wheel *w, int pos, int32_t step, int n)
{
    if (pos >= 0) {
        w->off = 0;
        if (w->last < 0) { se_grab(s); w->last = pos; w->gap = 0; return; }
        w->gap += n;
        int d = pos - w->last;
        if (d < -SE_WHEEL_STEPS / 2) d += SE_WHEEL_STEPS;
        else if (d > SE_WHEEL_STEPS / 2) d -= SE_WHEEL_STEPS;
        if (d) {
            /* a stroke that starts from rest must not crawl in */
            int32_t lag = w->gap > 44100 / 25 ? 44100 / 25 : w->gap;
            se_move(s, d * step, lag);
            w->last = pos; w->gap = 0;
        } else {
            se_grab(s);
        }
    } else if (w->last >= 0) {
        w->off += n;
        if (w->off > 44100 / 25) { w->last = -1; se_release(s); }
    }
}

static inline int32_t se_wrap(const struct scratch *s, int32_t f)
{
    if (!s->loop) return f < 0 ? 0 : f >= s->avail ? s->avail - 1 : f;
    f %= s->len;
    return f < 0 ? f + s->len : f;
}

/* 4-point cubic Hermite between src[f] and src[f+1], frac in Q16 */
static inline int32_t se_sample(const struct scratch *s, int64_t p)
{
    int32_t f = (int32_t)(p >> 16);
    int32_t t = (int32_t)(p & 0xffff);
    int32_t xm = s->src[se_wrap(s, f - 1)], x0 = s->src[se_wrap(s, f)];
    int32_t x1 = s->src[se_wrap(s, f + 1)], x2 = s->src[se_wrap(s, f + 2)];
    int32_t c1 = (x1 - xm) / 2;
    int32_t c2 = xm - (5 * x0) / 2 + 2 * x1 - x2 / 2;
    int32_t c3 = (x2 - xm) / 2 + (3 * (x0 - x1)) / 2;
    int64_t y = c3;
    y = ((y * t) >> 16) + c2;
    y = ((y * t) >> 16) + c1;
    y = ((y * t) >> 16) + x0;
    return (int32_t)y;
}

/* where the platter wants to go for the next block */
static inline int32_t se_target(const struct scratch *s)
{
    if (s->touch) {
        /* follow the hand: cover the distance in about `lag` samples */
        int64_t err = s->hand - s->pos;
        int64_t v = err / s->lag;
        if (v > SE_MAXV) v = SE_MAXV;
        if (v < -SE_MAXV) v = -SE_MAXV;
        return (int32_t)v;
    }
    return s->motor;
}

/* fill `n` mono frames */
static inline void se_render(struct scratch *s, int16_t *out, int n)
{
    const int64_t len16 = (int64_t)s->len << 16;
    while (n > 0) {
        int m = n < SE_BLOCK ? n : SE_BLOCK;
        int32_t want = se_target(s);
        int32_t v0 = s->vel, v1;
        if (s->touch) {
            /* hand is stiff: reach the hand speed fast, but not in one step */
            v1 = v0 + (want - v0) / 3;
        } else {
            /* motor torque: about 4x normal speed per second */
            int32_t step = (4 * SE_ONE / 44100) * SE_BLOCK;
            if (want > v0 + step) v1 = v0 + step;
            else if (want < v0 - step) v1 = v0 - step;
            else v1 = want;
        }
        for (int i = 0; i < m; i++) {
            int32_t v = v0 + (int32_t)(((int64_t)(v1 - v0) * (i + 1)) / m);
            s->pos += v;
            int32_t x;
            if (s->loop) {
                if (s->pos < 0) s->pos += len16;
                if (s->pos >= len16) s->pos -= len16;
                x = se_sample(s, s->pos);
            } else {
                /* a song stops at both ends; past what is there: silence */
                int64_t top = s->avail > 2 ? (int64_t)(s->avail - 2) << 16 : 0;
                if (s->pos < 0) s->pos = 0;
                s->at_end = s->pos >= top;
                if (s->at_end) s->pos = top;
                x = s->avail > 2 && !s->at_end ? se_sample(s, s->pos) : 0;
            }
            int32_t av = v < 0 ? -v : v;
            /* fast whips: soften with a one-pole low-pass (alpha = 1/speed) */
            if (av > SE_ONE + SE_ONE / 2) {
                int32_t a = (int32_t)(((int64_t)SE_ONE * SE_ONE) / av);
                s->lp += (int32_t)(((int64_t)(x - s->lp) * a) >> 16);
                x = s->lp;
            } else {
                s->lp = x;
            }
            /* cartridge output follows groove speed below normal speed */
            if (av < SE_ONE) x = (int32_t)(((int64_t)x * av) >> 16);
            if (x > 32767) x = 32767;
            if (x < -32768) x = -32768;
            *out++ = (int16_t)x;
        }
        s->vel = v1;
        n -= m;
    }
}

#endif
