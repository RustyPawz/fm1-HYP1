/* SPDX-License-Identifier: GPL-3.0-only */
/* ACD-1's acid bass (firmware/src/dsp/acid.c): checks, and renders to listen to in build/acid/.
 *   cc -O2 -ffp-contract=off -std=c99 -Ifirmware/src/dsp -o build/host/acid_test tests/host/acid_test.c \
 *      firmware/src/dsp/acid.c -lm && build/host/acid_test build/acid */
#include "acid.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define SR 44100
static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

/* ---- a step, as ACD-1's sequencer will keep it ---- */
enum { G_REST, G_NOTE, G_TIE };
typedef struct {
    int note, gate, acc, slide;
} step_t;

/* play n steps (looped) at bpm into buf for `frames`. A Slide step holds its gate into the next note, which
 * glides; a Tie holds the note before it; otherwise the gate is held half a step. knob(), when given, is called
 * each 64 frames with the time in seconds to move the knobs. */
static void play(acid_t *v, const step_t *st, int n, float bpm, float *buf, int frames,
                 void (*knob)(acid_t *, float))
{
    double step_len = 60.0 / bpm / 4.0 * SR;
    int f = 0, i = 0;
    while (f < frames) {
        const step_t *s = &st[i % n], *prev = &st[(i + n - 1) % n], *next = &st[(i + 1) % n];
        int start = (int)(i * step_len + 0.5), end = (int)((i + 1) * step_len + 0.5);
        int off = start + (int)(step_len * 0.5);
        int held = 0;
        if (s->gate == G_NOTE) {
            acid_note(v, s->note, s->acc, prev->gate != G_REST && prev->slide);
            held = s->slide || next->gate == G_TIE;
        } else if (s->gate == G_TIE) {
            held = s->slide || next->gate == G_TIE;
        } else {
            acid_gate_off(v);
        }
        for (int t = start; t < end && t < frames; t += 64) {
            int m = 64;
            if (t + m > end)
                m = end - t;
            if (t + m > frames)
                m = frames - t;
            if (!held && t <= off && off < t + m) {
                int a = off - t;
                if (knob)
                    knob(v, (float)t / SR);
                acid_render(v, buf + t, a);
                acid_gate_off(v);
                acid_render(v, buf + off, m - a);
                continue;
            }
            if (knob)
                knob(v, (float)t / SR);
            acid_render(v, buf + t, m);
        }
        f = end;
        i++;
    }
}

static void write_wav(const char *dir, const char *name, const float *buf, int n)
{
    char path[512];
    FILE *fp;
    unsigned char h[44];
    unsigned int data = (unsigned int)n * 2u, riff = data + 36u, sr = SR, br = SR * 2u;
    float peak = 0.0f;
    snprintf(path, sizeof path, "%s/%s", dir, name);
    fp = fopen(path, "wb");
    if (!fp) {
        printf("can't write %s\n", path);
        fails++;
        return;
    }
    memcpy(h, "RIFF", 4);
    h[4] = riff; h[5] = riff >> 8; h[6] = riff >> 16; h[7] = riff >> 24;
    memcpy(h + 8, "WAVEfmt ", 8);
    h[16] = 16; h[17] = h[18] = h[19] = 0;
    h[20] = 1; h[21] = 0; h[22] = 1; h[23] = 0;
    h[24] = sr; h[25] = sr >> 8; h[26] = sr >> 16; h[27] = sr >> 24;
    h[28] = br; h[29] = br >> 8; h[30] = br >> 16; h[31] = br >> 24;
    h[32] = 2; h[33] = 0; h[34] = 16; h[35] = 0;
    memcpy(h + 36, "data", 4);
    h[40] = data; h[41] = data >> 8; h[42] = data >> 16; h[43] = data >> 24;
    fwrite(h, 1, 44, fp);
    for (int i = 0; i < n; i++) {
        float x = buf[i];
        short s;
        if (fabsf(x) > peak)
            peak = fabsf(x);
        if (x > 1.0f) x = 1.0f;
        if (x < -1.0f) x = -1.0f;
        s = (short)(x * 32000.0f);
        fputc(s & 255, fp);
        fputc((s >> 8) & 255, fp);
    }
    fclose(fp);
    printf("  wrote %s (peak %.2f)\n", path, peak);
    CHECK(peak < 1.0f, "%s clips (peak %.2f)", name, peak);
    CHECK(peak > 0.1f, "%s is nearly silent (peak %.2f)", name, peak);
}

static float rms(const float *b, int n)
{
    double s = 0;
    for (int i = 0; i < n; i++)
        s += (double)b[i] * b[i];
    return (float)sqrt(s / (n > 0 ? n : 1));
}

/* the frequency of a plain tone: rising zero crossings over the window */
static float freq(const float *b, int n)
{
    int first = -1, last = -1, count = 0;
    for (int i = 1; i < n; i++)
        if (b[i - 1] < 0.0f && b[i] >= 0.0f) {
            if (first < 0)
                first = i;
            last = i;
            count++;
        }
    if (count < 2)
        return 0.0f;
    return (float)(count - 1) * SR / (float)(last - first);
}

static float mtof(float m) { return 440.0f * powf(2.0f, (m - 69.0f) / 12.0f); }

/* ---- the lines ---- */
#define A1 33
#define C2 36
#define D2 38
#define DS2 39
#define E2 40
#define G2 43
#define A2 45
static const step_t LINE[16] = {
    {A1, G_NOTE, 1, 0}, {A1, G_NOTE, 0, 0}, {A2, G_NOTE, 0, 1}, {G2, G_NOTE, 0, 0},
    {0, G_REST, 0, 0},  {A1, G_NOTE, 1, 0}, {C2, G_NOTE, 0, 1}, {DS2, G_NOTE, 1, 0},
    {A1, G_NOTE, 0, 0}, {0, G_TIE, 0, 0},   {A2, G_NOTE, 1, 1}, {G2, G_NOTE, 0, 0},
    {A1, G_NOTE, 0, 0}, {0, G_REST, 0, 0},  {E2, G_NOTE, 1, 0}, {A1, G_NOTE, 0, 1},
};
static const step_t SLIDES[16] = {
    {A1, G_NOTE, 0, 1}, {A2, G_NOTE, 1, 1}, {E2, G_NOTE, 0, 1}, {C2, G_NOTE, 0, 0},
    {A1, G_NOTE, 1, 0}, {0, G_TIE, 0, 1},   {D2, G_NOTE, 0, 1}, {DS2, G_NOTE, 1, 1},
    {E2, G_NOTE, 0, 0}, {A1, G_NOTE, 1, 0}, {A1, G_NOTE, 0, 1}, {A2, G_NOTE, 1, 0},
    {0, G_REST, 0, 0},  {G2, G_NOTE, 0, 1}, {A2, G_NOTE, 1, 1}, {A1, G_NOTE, 0, 0},
};

/* the cutoff swept up over the render and back, the way it's played */
static float sweep_len;
static void sweep_knob(acid_t *v, float t)
{
    float x = t / sweep_len;
    float tri = x < 0.5f ? x * 2.0f : 2.0f - x * 2.0f;
    v->cutoff = 0.12f + 0.55f * tri;
}

int main(int argc, char **argv)
{
    const char *dir = argc > 1 ? argv[1] : "build/acid";
    static float buf[SR * 20];
    acid_t v;

    /* 1. stable: random knobs and random lines, never NaN, never runaway */
    srand(1);
    for (int r = 0; r < 200; r++) {
        step_t st[16];
        float worst = 0.0f;
        acid_init(&v, SR);
        v.cutoff = rand() / (float)RAND_MAX;
        v.reso = rand() / (float)RAND_MAX;
        v.envmod = rand() / (float)RAND_MAX;
        v.decay = rand() / (float)RAND_MAX;
        v.accent = rand() / (float)RAND_MAX;
        v.drive = rand() / (float)RAND_MAX;
        v.tone = rand() / (float)RAND_MAX;
        v.tune = rand() / (float)RAND_MAX * 2.0f - 1.0f;
        v.wave = rand() & 1;
        if (r < 10)
            v.reso = 1.0f;             /* the edge, every time */
        for (int i = 0; i < 16; i++) {
            st[i].note = 24 + rand() % 48;
            st[i].gate = rand() % 3;
            st[i].acc = rand() & 1;
            st[i].slide = rand() & 1;
        }
        memset(buf, 0, sizeof(float) * SR);
        play(&v, st, 16, 90.0f + rand() % 80, buf, SR, NULL);
        for (int i = 0; i < SR; i++) {
            if (!(buf[i] == buf[i]) || fabsf(buf[i]) > worst)
                worst = buf[i] == buf[i] ? fabsf(buf[i]) : 1e9f;
        }
        CHECK(worst < 2.0f, "run %d: peak %g", r, worst);
    }

    /* 2. an accent is louder */
    {
        float a, b;
        acid_init(&v, SR);
        memset(buf, 0, sizeof(float) * SR);
        acid_note(&v, 36, 0, 0);
        acid_render(&v, buf, 4410);
        a = rms(buf, 4410);
        acid_init(&v, SR);
        memset(buf, 0, sizeof(float) * SR);
        acid_note(&v, 36, 1, 0);
        acid_render(&v, buf, 4410);
        b = rms(buf, 4410);
        CHECK(b > a * 1.4f, "accent %.3f vs plain %.3f", b, a);
    }

    /* 3. a slide glides there without triggering the envelopes again */
    {
        float f0, fmid, f1, meg_before;
        acid_init(&v, SR);
        v.cutoff = 1.0f;
        v.reso = 0.0f;
        v.envmod = 0.0f;
        memset(buf, 0, sizeof(float) * SR);
        acid_note(&v, 36, 0, 0);
        acid_render(&v, buf, 8820);
        f0 = freq(buf + 2205, 6615);
        meg_before = v.meg;
        acid_note(&v, 48, 0, 1);
        CHECK(v.meg == meg_before, "the slide triggered the filter envelope");
        acid_render(&v, buf + 8820, 13230);
        fmid = freq(buf + 8820 + 220, 1544);         /* 5..40 ms in */
        f1 = freq(buf + 8820 + 6615, 6615);          /* 150..300 ms in */
        CHECK(fabsf(f0 - mtof(36)) < 1.5f, "before: %.1f Hz, want %.1f", f0, mtof(36));
        CHECK(fmid > f0 * 1.1f && fmid < f1 * 0.95f, "mid-slide %.1f Hz (from %.1f to %.1f)", fmid, f0, f1);
        CHECK(fabsf(f1 - mtof(48)) < 2.0f, "after: %.1f Hz, want %.1f", f1, mtof(48));
    }

    /* 4. accents close together build the sweep: the cutoff peaks higher on the fourth than on the first */
    {
        float peak1 = 0.0f, peak4 = 0.0f;
        int step = (int)(60.0 / 130.0 / 4.0 * SR);
        acid_init(&v, SR);
        for (int i = 0; i < 4; i++) {
            float pk = 0.0f;
            acid_note(&v, 36, 1, 0);
            for (int t = 0; t < step; t += ACID_CTL) {
                acid_render(&v, buf, ACID_CTL);
                if (acid_cutoff_hz(&v) > pk)
                    pk = acid_cutoff_hz(&v);
            }
            if (i == 0)
                peak1 = pk;
            peak4 = pk;
        }
        CHECK(peak4 > peak1 * 1.15f, "sweep: 1st %.0f Hz, 4th %.0f Hz", peak1, peak4);
    }

    /* 5. the gate lets go quickly */
    {
        acid_init(&v, SR);
        memset(buf, 0, sizeof(float) * SR);
        acid_note(&v, 36, 1, 0);
        acid_render(&v, buf, 4410);
        acid_gate_off(&v);
        acid_render(&v, buf + 4410, 4410);
        CHECK(rms(buf + 4410 + 2205, 2205) < 1e-3f, "still sounding 50 ms after the gate: %g",
              rms(buf + 4410 + 2205, 2205));
    }

    /* 6. how fast (information: the FM-1 is far slower than this machine) */
    {
        clock_t c0 = clock();
        int n = SR * 10;
        acid_init(&v, SR);
        memset(buf, 0, sizeof(float) * n);
        play(&v, LINE, 16, 128.0f, buf, n, NULL);
        printf("  speed: %.1f ns a frame here\n", (double)(clock() - c0) / CLOCKS_PER_SEC * 1e9 / n);
    }

    /* the renders, to listen to */
    {
        int n = (int)(60.0 / 128.0 * 4 * 8 * SR);    /* eight bars */
        acid_init(&v, SR);
        v.reso = 0.78f; v.envmod = 0.6f; v.decay = 0.35f; v.accent = 0.75f;
        sweep_len = (float)n / SR;
        memset(buf, 0, sizeof(float) * n);
        play(&v, LINE, 16, 128.0f, buf, n, sweep_knob);
        write_wav(dir, "acid_line.wav", buf, n);

        acid_init(&v, SR);
        v.wave = ACID_SQUARE; v.reso = 0.86f; v.envmod = 0.7f; v.decay = 0.25f; v.accent = 0.8f;
        v.drive = 0.6f; v.tone = 0.6f; v.level = 0.9f;
        memset(buf, 0, sizeof(float) * n);
        play(&v, LINE, 16, 128.0f, buf, n, sweep_knob);
        write_wav(dir, "acid_square_drive.wav", buf, n);

        acid_init(&v, SR);
        v.reso = 0.7f; v.envmod = 0.45f; v.decay = 0.6f; v.accent = 0.6f;
        memset(buf, 0, sizeof(float) * n);
        play(&v, SLIDES, 16, 124.0f, buf, n, sweep_knob);
        write_wav(dir, "acid_slides.wav", buf, n);
    }

    if (fails)
        printf("%d failed\n", fails);
    else
        printf("acid: all passed\n");
    return fails ? 1 : 0;
}
