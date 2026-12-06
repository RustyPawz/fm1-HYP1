/* SPDX-License-Identifier: GPL-3.0-only */
/* RTM-8's drums: every lane and model hit, its peak and length in range, nothing left sounding, no NaN; each
 * rendered to a WAV in the folder given (to listen to), and the cost of a busy bar measured. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "drums.h"

#define SR 44100
static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL: " __VA_ARGS__); printf("\n"); fails++; } } while (0)

static void wav(const char *path, const float *x, int n)
{
    FILE *f = fopen(path, "wb");
    int i;
    unsigned v;
    if (!f)
        return;
    fwrite("RIFF", 1, 4, f);
    v = 36 + n * 2; fwrite(&v, 4, 1, f);
    fwrite("WAVEfmt ", 1, 8, f);
    v = 16; fwrite(&v, 4, 1, f);
    v = 1 | 1 << 16; fwrite(&v, 4, 1, f);
    v = SR; fwrite(&v, 4, 1, f);
    v = SR * 2; fwrite(&v, 4, 1, f);
    v = 2 | 16 << 16; fwrite(&v, 4, 1, f);
    fwrite("data", 1, 4, f);
    v = n * 2; fwrite(&v, 4, 1, f);
    for (i = 0; i < n; i++) {
        float s = x[i] > 1.0f ? 1.0f : x[i] < -1.0f ? -1.0f : x[i];
        short q = (short)(s * 32767.0f);
        fwrite(&q, 2, 1, f);
    }
    fclose(f);
}

int main(int argc, char **argv)
{
    static dr_t d;
    static float l[SR * 3], r[SR * 3], a[SR * 3], b[SR * 3];
    const char *dir = argc > 1 ? argv[1] : NULL;
    int lane, m, n = SR * 3;
    for (lane = 0; lane < DR_NLANE; lane++)
        for (m = 0; m < DR_NMODEL; m++) {
            float peak = 0.0f, last = 0.0f;
            int i, end = 0;
            dr_init(&d, SR);
            d.l[lane].model = m;
            memset(l, 0, sizeof l); memset(r, 0, sizeof r); memset(a, 0, sizeof a); memset(b, 0, sizeof b);
            dr_hit(&d, lane, 1.0f);
            for (i = 0; i < n; i += 32)
                dr_render(&d, 32, l + i, r + i, a + i, b + i);
            for (i = 0; i < n; i++) {
                float v = fabsf(l[i]);
                CHECK(l[i] == l[i], "%s %s: NaN", DR_LANE_NAME[lane], DR_MODEL_NAME[lane][m]);
                if (l[i] != l[i])
                    break;
                if (v > peak)
                    peak = v;
                if (v > 0.003f)
                    end = i;
            }
            last = (float)end / SR;
            printf("  %-10s %-8s peak %.2f  length %.2f s\n", DR_LANE_NAME[lane], DR_MODEL_NAME[lane][m], peak, last);
            CHECK(peak > 0.08f && peak < 1.2f, "%s %s: peak %.2f", DR_LANE_NAME[lane], DR_MODEL_NAME[lane][m], peak);
            CHECK(last > 0.01f && last < 2.6f, "%s %s: length %.2f", DR_LANE_NAME[lane], DR_MODEL_NAME[lane][m], last);
            CHECK(!d.l[lane].on, "%s %s: still on", DR_LANE_NAME[lane], DR_MODEL_NAME[lane][m]);
            if (dir) {
                char p[256];
                snprintf(p, sizeof p, "%s/drum-%s-%s.wav", dir, DR_LANE_SHORT[lane], DR_MODEL_NAME[lane][m]);
                wav(p, l, end + SR / 10 < n ? end + SR / 10 : n);
            }
        }
    {   /* the closed hat closes the open */
        int i;
        dr_init(&d, SR);
        dr_hit(&d, DR_OH, 1.0f);
        for (i = 0; i < 4410; i += 32)
            dr_render(&d, 32, l, r, a, b);
        dr_hit(&d, DR_CH, 1.0f);
        for (i = 0; i < 4410; i += 32)
            dr_render(&d, 32, l, r, a, b);
        CHECK(!d.l[DR_OH].on, "the open hat rings on after a closed hat");
    }
    {   /* cost: all six lanes sounding at once, a second of it */
        clock_t t0;
        int i, k;
        double ns;
        dr_init(&d, SR);
        d.l[DR_PC].model = 2;
        t0 = clock();
        for (k = 0; k < 20; k++) {
            for (lane = 0; lane < DR_NLANE; lane++)
                if (lane != DR_CH)
                    dr_hit(&d, lane, 1.0f);
            for (i = 0; i < SR / 4; i += 32)
                dr_render(&d, 32, l, r, a, b);
        }
        ns = (double)(clock() - t0) / CLOCKS_PER_SEC * 1e9 / (20.0 * SR / 4);
        printf("  five lanes at once: %.0f ns a frame on this machine\n", ns);
    }
    if (dir) {   /* a bar to hear: kick, hats, snare, clap */
        static float bar[SR * 2];
        int s, i, pos = 0, step = SR * 60 / 124 / 4;
        dr_init(&d, SR);
        memset(bar, 0, sizeof bar);
        for (s = 0; s < 16 && pos + step < SR * 2; s++) {
            if (s % 4 == 0) dr_hit(&d, DR_BD, s == 0 ? 1.0f : 0.6f);
            if (s % 8 == 4) { dr_hit(&d, DR_SD, 0.6f); dr_hit(&d, DR_CP, 0.6f); }
            dr_hit(&d, s % 4 == 2 ? DR_OH : DR_CH, s % 4 == 2 ? 0.8f : 0.5f);
            if (s == 14) dr_hit(&d, DR_PC, 0.6f);
            for (i = 0; i < step; i += 32)
                dr_render(&d, 32, bar + pos + i, r, a, b);
            pos += step;
        }
        { char p[256]; snprintf(p, sizeof p, "%s/drum-bar.wav", dir); wav(p, bar, pos); }
    }
    printf(fails ? "drums: %d failed\n" : "drums: all ok\n", fails);
    return fails != 0;
}
