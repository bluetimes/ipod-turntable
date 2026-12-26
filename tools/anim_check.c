/* PC check: C animation frames vs the JS scene (art/export_anim.js refs) */
#include <stdio.h>
#include <string.h>
#include "turntable_compose.h"
static uint16_t fb[GFX_W * GFX_H], ref[GFX_W * GFX_H];
static uint32_t intro_spin_at(int f) {
    if (f < SPIN_N) return intro_spin[f];
    return intro_spin[SPIN_N - 1] + (uint32_t)(((int64_t)(f - SPIN_N + 1) * REV24_Q8 + 128) >> 8);
}
static int check(const char *name) {
    char p[256]; snprintf(p, sizeof p, "build/%s.bin", name);
    FILE *fl = fopen(p, "rb"); if (!fl) { printf("%s: missing\n", name); return 1; }
    fread(ref, 2, GFX_W * GFX_H, fl); fclose(fl);
    int diff = 0, fx = -1, fy = -1;
    for (int k = 0; k < GFX_W * GFX_H; k++) if (fb[k] != ref[k]) { if (!diff) { fx = k % GFX_W; fy = k / GFX_W; } diff++; }
    printf("%-10s %5d pixels differ", name, diff);
    if (diff) printf("  (first at %d,%d: C %04x JS %04x)", fx, fy, fb[fy*GFX_W+fx], ref[fy*GFX_W+fx]);
    printf("\n");
    if (diff) { char q[256]; snprintf(q, sizeof q, "build/c_%s.bin", name); FILE *o = fopen(q, "wb"); fwrite(fb, 2, GFX_W*GFX_H, o); fclose(o); }
    return diff;
}
int main(void) {
    tt_lab = label565[0];
    static const int fi[] = {5, 20, 30, 35, 45, 55, 60, 66, 70, 100, 125, 133, 137, 145, 160, 180, 188};
    static const int fo[] = {3, 15, 30, 45, 52, 60, 68, 75, 85, 100};
    const int load = 60, clean1 = INTRO_CLEAN + load;
    uint8_t dust[N_SPECK];
    char nm[32];
    for (unsigned i = 0; i < sizeof fi / sizeof fi[0]; i++) {
        int f = fi[i];
        const struct anim_f *F = f <= INTRO_CLEAN ? &intro_pre[f] : f < clean1 ? &intro_pre[INTRO_CLEAN] : &intro_post[f - clean1];
        tt_intro_dust(dust, f, INTRO_CLEAN, load, clean1 + INTRO_BRUSH_OUT_AFTER_CLEAN, intro_spin_at(f), intro_spin_at(INTRO_CLEAN));
        tt_compose(fb, F, intro_spin_at(f), dust);
        snprintf(nm, sizeof nm, "intro_%d", f); check(nm);
    }
    for (unsigned i = 0; i < sizeof fo / sizeof fo[0]; i++) {
        int f = fo[i];
        tt_compose(fb, &outro_f[f], outro_spin[f], NULL);
        snprintf(nm, sizeof nm, "outro_%d", f); check(nm);
    }
    static const int fc[] = {3, 8, 12, 13, 18, 27, 33};
    for (unsigned i = 0; i < sizeof fc / sizeof fc[0]; i++) {
        int f = fc[i];
        tt_compose_change(fb, &change_f[f], 1, (uint32_t)(((int64_t)f * REV24_Q8 + 128) >> 8), label565[0], label565[1]);
        snprintf(nm, sizeof nm, "change_%d", f); check(nm);
    }
    static const struct { const char *name, *text; int shown, scroll; } tp[] = {
        {"tape_a", "ביט בדיקה", 999, 0}, {"tape_b", "נסיעה באמצע הלילה", 12, 9}, {"tape_c", "AB 12 גץ", 999, 0}};
    for (unsigned i = 0; i < 3; i++) {
        uint32_t cp[64]; int n = tt_utf8(tp[i].text, cp, 64);
        memcpy(fb, deck565, sizeof fb);
        tt_arm(fb, outro_f[OUTRO_N - 1].aux, outro_f[OUTRO_N - 1].auy, 2);
        tt_tape(fb, 0, cp, n, tp[i].shown, tp[i].scroll);
        check(tp[i].name);
    }
    tt_lab = label565[0];
    /* the play screen still matches too */
    memcpy(fb, gfx_bg, sizeof fb); tt_draw_record(fb, (uint16_t)(0.7 / 6.283185307 * 65536)); check("ref_0.7");
    return 0;
}
