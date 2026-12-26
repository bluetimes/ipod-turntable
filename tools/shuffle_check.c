#include <stdio.h>
#include <stdint.h>
#define DEC_MAXSONGS 2000
static int n_user;
static uint16_t dec_order[DEC_MAXSONGS];
static void dec_shuffle(int first, uint32_t seed)
{
    if (n_user > DEC_MAXSONGS) n_user = DEC_MAXSONGS;
    for (int i = 0; i < n_user; i++) dec_order[i] = (uint16_t)i;
    int lo = 0;                                         /* first slot that moves */
    if (first >= 0 && first < n_user) {
        dec_order[0] = (uint16_t)first; dec_order[first] = 0; lo = 1;
    }
    uint32_t r = seed | 1;
    for (int i = n_user - 1; i > lo; i--) {             /* Fisher-Yates over lo..n-1 */
        r ^= r << 13; r ^= r >> 17; r ^= r << 5;       /* xorshift32 */
        int j = lo + (int)(r % (uint32_t)(i - lo + 1));
        uint16_t t = dec_order[i]; dec_order[i] = dec_order[j]; dec_order[j] = t;
    }
}
int main(void)
{
    int bad = 0, firsts[56] = {0}, same_as_prev = 0;
    uint16_t prev[56];
    for (int seed = 1; seed <= 5000; seed++) {
        n_user = 56;
        dec_shuffle(-1, (uint32_t)seed * 2654435761u ^ 56u);
        int seen[56] = {0};
        for (int i = 0; i < 56; i++) seen[dec_order[i]]++;
        for (int i = 0; i < 56; i++) if (seen[i] != 1) bad++;
        for (int i = 0; i < 56; i++)   /* neighbours, the list wraps around */
            if (dec_order[i] == dec_order[(i + 1) % 56]) bad++;
        firsts[dec_order[0]]++;
        if (seed > 1) { int s = 1; for (int i = 0; i < 56; i++) if (prev[i] != dec_order[i]) s = 0; same_as_prev += s; }
        for (int i = 0; i < 56; i++) prev[i] = dec_order[i];
    }
    int mn = 99999, mx = 0; for (int i = 0; i < 56; i++) { if (firsts[i] < mn) mn = firsts[i]; if (firsts[i] > mx) mx = firsts[i]; }
    printf("errors %d | identical orders %d | first song spread min %d max %d (expect ~89)\n", bad, same_as_prev, mn, mx);
    n_user = 2; dec_shuffle(-1, 7); printf("2 songs: %d %d\n", dec_order[0], dec_order[1]);
    n_user = 1; dec_shuffle(-1, 7); printf("1 song: %d\n", dec_order[0]);
    return 0;
}
