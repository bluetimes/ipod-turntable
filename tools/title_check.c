/* PC check: draws titles on the tape and prints them as text art */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#define TT_MEMCPY memcpy
#include "turntable_compose.h"
static uint16_t fb[GFX_W * GFX_H];
int main(void)
{
    const char *t[] = { "Daft Punk", "בום באפ", "שיר של Daft Punk 2", "Track 12 - Intro" };
    for (int k = 0; k < 4; k++) {
        uint32_t cp[64]; int n = tt_utf8(t[k], cp, 64);
        tt_tape(fb, 0, cp, n, n, 0);
        printf("%s  (base %s)\n", t[k], tt_base(cp, n) == TT_RTL ? "RTL" : "LTR");
        for (int y = 0; y < 6; y++) {
            for (int x = 0; x < TITLE_W; x++) putchar(fb[(TITLE_Y + y) * GFX_W + TITLE_X + x] == ink565 ? '#' : ' ');
            putchar('\n');
        }
    }
    return 0;
}
