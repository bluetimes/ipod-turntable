/* PC check: C record drawing vs the JS scene at the same angle */
#include <stdio.h>
#include <string.h>
#include "turntable_draw.h"
static uint16_t fb[GFX_W * GFX_H], ref[GFX_W * GFX_H];
int main(int argc, char **argv) {
    for (int i = 1; i + 1 < argc; i += 2) {
        double a; sscanf(argv[i], "%lf", &a);
        FILE *f = fopen(argv[i + 1], "rb"); fread(ref, 2, GFX_W * GFX_H, f); fclose(f);
        memcpy(fb, gfx_bg, sizeof fb);
        tt_draw_record(fb, (uint16_t)(a / 6.283185307 * 65536));
        int diff = 0; for (int k = 0; k < GFX_W * GFX_H; k++) if (fb[k] != ref[k]) diff++;
        printf("angle %.1f: %d pixels differ\n", a, diff);
    }
    return 0;
}
