/* PC harness: runs scratch_engine.h with scripted wheel gestures and writes a WAV.
   usage: harness in_mono_s16.wav out.wav */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "scratch_engine.h"

#define SR 44100
#define CLICK 1100           /* frames one wheel click moves the record (same as plugin) */

static struct scratch S;
static int16_t *out; static long on;

static void run(double sec)
{
    long n = (long)(sec * SR);
    se_render(&S, out + on, (int)n);
    on += n;
}

/* `clicks` wheel clicks (sign = direction) spread over `sec` seconds */
static void stroke(int clicks, double sec)
{
    int c = clicks < 0 ? -clicks : clicks, d = clicks < 0 ? -1 : 1;
    double gap = sec / c;
    for (int i = 0; i < c; i++) {
        se_move(&S, d * CLICK, (int)(gap * SR));
        run(gap);
    }
}

int main(int argc, char **argv)
{
    FILE *f = fopen(argv[1], "rb");
    fseek(f, 0, SEEK_END); long sz = ftell(f) - 44; fseek(f, 44, SEEK_SET);
    int16_t *src = malloc(sz); fread(src, 1, sz, f); fclose(f);
    se_init(&S, src, (int32_t)(sz / 2));
    S.vel = SE_ONE;
    out = calloc(SR * 60, 2);

    run(2.61);                                    /* plain play, one bar */
    /* baby scratches: forward-back, 4 times */
    for (int k = 0; k < 4; k++) { stroke(6, 0.11); stroke(-6, 0.11); }
    se_release(&S); run(2.6);
    /* hold the record still a moment (silence), then let it go */
    se_grab(&S); run(0.3); se_release(&S); run(2.0);
    /* slow drag back, then fast push forward (a "tear") */
    stroke(-10, 0.45); stroke(10, 0.12); stroke(-4, 0.2); stroke(8, 0.1);
    se_release(&S); run(2.6);
    /* rhythmic scratches on the beat: short pushes every eighth note */
    for (int k = 0; k < 8; k++) { stroke(3, 0.06); stroke(-3, 0.06); S.touch = true; run(0.206); }
    se_release(&S); run(2.0);
    /* stop button: platter spins down, then starts again */
    S.motor = 0; run(1.0); S.motor = SE_ONE; run(2.5);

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
