/* PC check of the iPod wheel path (se_wheel): a scripted thumb on the 96-step
   wheel, read every 256 samples like get_more does, written to a WAV.
   usage: wheel_check in_mono_s16.wav out.wav */
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include "scratch_engine.h"

#define SR 44100
#define CHUNK 256
#define WHEEL_STEP 280

static struct scratch S;
static struct se_wheel W;
static int16_t *out; static long on;
static double ang;           /* thumb angle in wheel steps (continuous) */
static int thumb;            /* 1 = on the wheel */
static long drops;           /* chunks the wheel "lost contact" while turning */

static void chunk(void)
{
    int pos = -1;
    if (thumb) {
        long a = (long)floor(ang);
        pos = (int)(((a % 96) + 96) % 96);
        if (drops && (on / CHUNK) % 23 == 0) pos = -1;   /* brief contact loss */
    }
    se_wheel(&S, &W, pos, WHEEL_STEP, CHUNK);
    se_render(&S, out + on, CHUNK);
    on += CHUNK;
}
static void idle(double sec) { for (long n = (long)(sec * SR / CHUNK); n > 0; n--) chunk(); }
/* move the thumb `steps` (sign = direction) in `sec`, eased like a hand */
static void stroke(double steps, double sec)
{
    long n = (long)(sec * SR / CHUNK);
    double a0 = ang;
    for (long i = 1; i <= n; i++) {
        double t = (double)i / n;
        ang = a0 + steps * (0.5 - 0.5 * cos(M_PI * t));
        chunk();
    }
}
static double rms(long a, long b)
{
    double s = 0;
    for (long i = a; i < b; i++) s += (double)out[i] * out[i];
    return sqrt(s / (b - a));
}

int main(int argc, char **argv)
{
    FILE *f = fopen(argv[1], "rb");
    fseek(f, 0, SEEK_END); long sz = ftell(f) - 44; fseek(f, 44, SEEK_SET);
    int16_t *src = malloc(sz); fread(src, 1, sz, f); fclose(f);
    se_init(&S, src, (int32_t)(sz / 2));
    S.loop = false; S.avail = (int32_t)(sz / 2);
    se_wheel_init(&W);
    S.vel = SE_ONE;
    out = calloc(SR * 60, 2);

    idle(2.0);                                            /* plays */
    long p0 = on;
    thumb = 1; idle(0.5);                                 /* thumb rests: held */
    long p1 = on;
    for (int k = 0; k < 4; k++) { stroke(24, 0.13); stroke(-24, 0.13); }   /* baby scratches */
    long p2 = on;
    idle(0.4);                                            /* hold again */
    long p3 = on;
    thumb = 0; idle(1.5);                                 /* let go: motor */
    thumb = 1; drops = 1;                                 /* fast chirps with contact loss */
    for (int k = 0; k < 6; k++) { stroke(12, 0.06); stroke(-12, 0.06); idle(0.12); }
    drops = 0;
    stroke(-40, 0.5); stroke(40, 0.15);                   /* slow drag back, fast push */
    thumb = 0; idle(2.0);

    long hold_skip = SR / 20;                             /* the record needs a moment to stop */
    printf("rms play %.0f | hold %.0f | scratch %.0f | hold2 %.0f | after release %.0f\n",
           rms(SR, 2 * SR), rms(p0 + hold_skip, p1), rms(p1, p2),
           rms(p2 + hold_skip, p3), rms(p3 + SR / 2, p3 + SR));

    FILE *o = fopen(argv[2], "wb");
    int32_t bytes = on * 2, v;
    fwrite("RIFF", 1, 4, o); v = 36 + bytes; fwrite(&v, 4, 1, o);
    fwrite("WAVEfmt ", 1, 8, o); v = 16; fwrite(&v, 4, 1, o);
    int16_t h[2] = { 1, 1 }; fwrite(h, 2, 2, o);
    v = SR; fwrite(&v, 4, 1, o); v = SR * 2; fwrite(&v, 4, 1, o);
    h[0] = 2; h[1] = 16; fwrite(h, 2, 2, o);
    fwrite("data", 1, 4, o); fwrite(&bytes, 4, 1, o);
    fwrite(out, 2, on, o); fclose(o);
    printf("wrote %.1f s\n", on / (double)SR);
    return 0;
}
