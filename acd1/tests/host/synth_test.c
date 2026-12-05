/* SPDX-License-Identifier: GPL-3.0-only */
/* ACD-1's lead and pad (firmware/src/dsp/lead.c, pad.c): checks, and with a render dir, renders to listen to:
 * a rolled lead, rolled pad chords, and the three voices together from the sequencer (build/acid/).
 *   cc -O2 -ffp-contract=off -std=c99 -Ifirmware/src/dsp -o build/host/synth_test tests/host/synth_test.c \
 *      firmware/src/dsp/lead.c firmware/src/dsp/pad.c firmware/src/dsp/acid.c firmware/src/dsp/acdseq.c -lm */
#include "acdseq.h"
#include "acid.h"
#include "lead.h"
#include "pad.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define SR 44100
static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static float L[SR * 20], R[SR * 20];

static float rms(const float *b, int n)
{
    double s = 0;
    for (int i = 0; i < n; i++)
        s += (double)b[i] * b[i];
    return (float)sqrt(s / (n > 0 ? n : 1));
}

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
    return count < 2 ? 0.0f : (float)(count - 1) * SR / (float)(last - first);
}

static float mtof(float m) { return 440.0f * powf(2.0f, (m - 69.0f) / 12.0f); }
static float rnd01(void) { return rand() / (float)RAND_MAX; }

static float peak_of(const float *b, int n)
{
    float p = 0.0f;
    for (int i = 0; i < n; i++) {
        if (!(b[i] == b[i]))
            return 1e9f;
        if (fabsf(b[i]) > p)
            p = fabsf(b[i]);
    }
    return p;
}

static void write_wav(const char *dir, const char *name, const float *l, const float *r, int n)
{
    char path[512];
    FILE *fp;
    int ch = r ? 2 : 1;
    unsigned data = (unsigned)n * 2u * (unsigned)ch, riff = data + 36u, br = SR * 2u * (unsigned)ch;
    unsigned char h[44] = { 'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0,
                            1, 0, (unsigned char)ch, 0, 0x44, 0xAC, 0, 0, 0, 0, 0, 0, (unsigned char)(2 * ch), 0, 16,
                            0, 'd', 'a', 't', 'a' };
    float pk = fmaxf(peak_of(l, n), r ? peak_of(r, n) : 0.0f);
    for (int i = 0; i < 4; i++) {
        h[4 + i] = (unsigned char)(riff >> (8 * i));
        h[28 + i] = (unsigned char)(br >> (8 * i));
        h[40 + i] = (unsigned char)(data >> (8 * i));
    }
    snprintf(path, sizeof path, "%s/%s", dir, name);
    fp = fopen(path, "wb");
    if (!fp) {
        printf("can't write %s\n", path);
        fails++;
        return;
    }
    fwrite(h, 1, 44, fp);
    for (int i = 0; i < n; i++)
        for (int c = 0; c < ch; c++) {
            float x = c ? r[i] : l[i];
            short s;
            x = x > 1.0f ? 1.0f : x < -1.0f ? -1.0f : x;
            s = (short)(x * 32000.0f);
            fputc(s & 255, fp);
            fputc((s >> 8) & 255, fp);
        }
    fclose(fp);
    printf("  wrote %s (peak %.2f)\n", path, (double)pk);
    CHECK(pk < 1.0f, "%s clips (peak %.2f)", name, (double)pk);
    CHECK(pk > 0.1f, "%s nearly silent (peak %.2f)", name, (double)pk);
}

/* ---- the trio: the sequencer driving all three voices ---- */
static acid_t A;
static lead_t Ld;
static pad_t P;
static int pad_held[4], pad_nheld;
static int pad_chord_mode;

static void out(void *ctx, int v, int type, int note, int acc, int slide, int chord)
{
    (void)ctx;
    if (v == SQ_BASS) {
        if (type == SQ_ON)
            acid_note(&A, note, acc, slide);
        else
            acid_gate_off(&A);
    } else if (v == SQ_LEAD) {
        if (type == SQ_ON)
            lead_note(&Ld, note, acc, slide);
        else
            lead_gate_off(&Ld);
    } else {
        int i;
        for (i = 0; i < pad_nheld; i++)
            pad_note_off(&P, pad_held[i]);
        pad_nheld = 0;
        if (type == SQ_ON) {
            int c = chord != CH_NONE ? chord : pad_chord_mode;
            pad_nheld = sq_chord(note, c, pad_held);
            for (i = 0; i < pad_nheld; i++)
                pad_note_on(&P, pad_held[i]);
        }
    }
}

int main(int argc, char **argv)
{
    lead_t v;
    static pad_t p;

    /* 1. both stable under random knobs and notes */
    srand(3);
    for (int run = 0; run < 100; run++) {
        float pk;
        lead_init(&v, SR);
        v.wave_a = rand() % 3;
        v.wave_b = rand() % LB_NWAVE;
        v.detune = rnd01(); v.pwm = rnd01(); v.cutoff = rnd01(); v.reso = run < 10 ? 1.0f : rnd01();
        v.env = rnd01(); v.decay = rnd01(); v.attack = rnd01(); v.dec = rnd01(); v.sustain = rnd01();
        v.release = rnd01(); v.vibrato = rnd01(); v.glide = rnd01(); v.tune = rnd01() * 2.0f - 1.0f;
        memset(L, 0, sizeof(float) * SR);
        for (int k = 0; k < 8; k++) {
            lead_note(&v, 30 + rand() % 70, rand() & 1, rand() & 1);
            lead_render(&v, L + k * 4410, 3000);
            if (rand() & 1)
                lead_gate_off(&v);
            lead_render(&v, L + k * 4410 + 3000, 1410);
        }
        pk = peak_of(L, 8 * 4410);
        CHECK(pk < 2.0f, "lead run %d: peak %g", run, (double)pk);

        pad_init(&p, SR);
        p.wave = rand() % 3; p.detune = rnd01(); p.octave = rand() % 3 - 1; p.cutoff = rnd01();
        p.reso = run < 10 ? 1.0f : rnd01(); p.lfo_depth = rnd01(); p.lfo_rate = rnd01(); p.attack = rnd01();
        p.decay = rnd01(); p.sustain = rnd01(); p.release = rnd01(); p.chorus = rnd01();
        memset(L, 0, sizeof(float) * SR);
        memset(R, 0, sizeof(float) * SR);
        for (int k = 0; k < 6; k++) {
            for (int m = 0; m < 3 + rand() % 3; m++)
                pad_note_on(&p, 36 + rand() % 50);
            pad_render(&p, L + k * 7000, R + k * 7000, 5000);
            pad_all_off(&p);
            pad_render(&p, L + k * 7000 + 5000, R + k * 7000 + 5000, 2000);
        }
        pk = fmaxf(peak_of(L, 42000), peak_of(R, 42000));
        CHECK(pk < 2.0f, "pad run %d: peak %g", run, (double)pk);
    }

    /* 2. the lead: in tune, glides, sustains, lets go, accents louder */
    {
        float f, fmid, s1, s2, a, b;
        lead_init(&v, SR);
        v.wave_b = LB_OFF; v.cutoff = 1.0f; v.reso = 0.0f; v.env = 0.0f; v.vibrato = 0.0f;
        memset(L, 0, sizeof(float) * SR * 2);
        lead_note(&v, 57, 0, 0);
        lead_render(&v, L, 8820);
        f = freq(L + 2205, 6615);
        CHECK(fabsf(f - mtof(57)) < 2.0f, "lead pitch %.1f Hz, want %.1f", (double)f, (double)mtof(57));
        v.glide = 0.35f;
        lead_note(&v, 69, 0, 1);
        lead_render(&v, L + 8820, 8820);
        fmid = freq(L + 8820 + 441, 2646);
        f = freq(L + 8820 + 6615, 2205);
        CHECK(fmid > mtof(57) * 1.05f && fmid < mtof(69) * 0.95f, "lead glide: %.1f Hz mid-way", (double)fmid);
        CHECK(fabsf(f - mtof(69)) < 3.0f, "lead after the glide %.1f Hz", (double)f);
        s1 = rms(L + 22050 - 8820, 2205);
        lead_render(&v, L + 17640, 8820);
        s2 = rms(L + 17640 + 6615, 2205);
        CHECK(fabsf(s1 - s2) < s1 * 0.1f, "lead sustain moved: %.3f then %.3f", (double)s1, (double)s2);
        lead_gate_off(&v);
        lead_render(&v, L + 26460, SR);
        CHECK(rms(L + 26460 + 30000, 4000) < 1e-3f, "lead still sounding after its release");
        CHECK(!lead_active(&v), "lead active after its release");

        lead_init(&v, SR);
        memset(L, 0, sizeof(float) * 8820);
        lead_note(&v, 60, 0, 0);
        lead_render(&v, L, 4410);
        a = rms(L, 4410);
        lead_init(&v, SR);
        memset(L, 0, sizeof(float) * 8820);
        lead_note(&v, 60, 1, 0);
        lead_render(&v, L, 4410);
        b = rms(L, 4410);
        CHECK(b > a * 1.25f, "lead accent %.3f vs %.3f", (double)b, (double)a);

        /* sync: brighter than the plain saw (more energy up top) */
        {
            float plain, synced;
            lead_init(&v, SR);
            v.cutoff = 1.0f; v.vibrato = 0.0f; v.wave_b = LB_SAW; v.detune = 0.0f;
            memset(L, 0, sizeof(float) * 8820);
            lead_note(&v, 48, 0, 0);
            lead_render(&v, L, 8820);
            plain = 0;
            for (int i = 4411; i < 8820; i++)
                plain += fabsf(L[i] - L[i - 1]);
            lead_init(&v, SR);
            v.cutoff = 1.0f; v.vibrato = 0.0f; v.wave_b = LB_SAW; v.detune = 0.9f;
            memset(L, 0, sizeof(float) * 8820);
            lead_note(&v, 48, 0, 0);
            lead_render(&v, L, 8820);
            synced = 0;
            for (int i = 4411; i < 8820; i++)
                synced += fabsf(L[i] - L[i - 1]);
            CHECK(synced > plain * 1.5f, "sync not brighter: %.1f vs %.1f", (double)synced, (double)plain);
        }
    }

    /* 3. the pad: four notes at most, a fifth steals the oldest, stereo with the chorus, mono without */
    {
        float diff = 0.0f;
        pad_init(&p, SR);
        for (int i = 0; i < 5; i++)
            pad_note_on(&p, 48 + i * 3);
        CHECK(pad_active(&p) == 4, "pad voices %d", pad_active(&p));
        {
            int has48 = 0, has60 = 0;
            for (int i = 0; i < PAD_NVOICE; i++) {
                has48 |= p.v[i].note == 48;
                has60 |= p.v[i].note == 60;
            }
            CHECK(!has48 && has60, "the fifth note didn't steal the oldest");
        }
        memset(L, 0, sizeof(float) * SR);
        memset(R, 0, sizeof(float) * SR);
        pad_render(&p, L, R, SR);
        for (int i = SR / 2; i < SR; i++)
            diff += fabsf(L[i] - R[i]);
        CHECK(diff > 1.0f && rms(L + SR / 2, SR / 2) > 0.02f, "pad: stereo %.2f, level %.3f", (double)diff,
              (double)rms(L + SR / 2, SR / 2));
        pad_all_off(&p);
        memset(L, 0, sizeof(float) * SR * 8);
        memset(R, 0, sizeof(float) * SR * 8);
        pad_render(&p, L, R, SR * 8);
        CHECK(pad_active(&p) == 0, "pad still sounding 8 s after release");

        pad_init(&p, SR);
        p.chorus = 0.0f;
        pad_note_on(&p, 57);
        memset(L, 0, sizeof(float) * SR);
        memset(R, 0, sizeof(float) * SR);
        pad_render(&p, L, R, SR);
        diff = 0.0f;
        for (int i = 0; i < SR; i++)
            diff += fabsf(L[i] - R[i]);
        CHECK(diff == 0.0f, "pad without chorus not mono");
        /* the same note again keeps its voice */
        pad_note_on(&p, 57);
        CHECK(pad_active(&p) == 1, "a repeated note took a second voice");
    }

    /* 4. how fast (information) */
    {
        clock_t c0 = clock();
        lead_init(&v, SR);
        memset(L, 0, sizeof(float) * SR * 10);
        lead_note(&v, 60, 0, 0);
        lead_render(&v, L, SR * 10);
        printf("  lead: %.1f ns a frame here\n", (double)(clock() - c0) / CLOCKS_PER_SEC * 1e9 / (SR * 10));
        c0 = clock();
        pad_init(&p, SR);
        for (int i = 0; i < 4; i++)
            pad_note_on(&p, 48 + i * 4);
        memset(R, 0, sizeof(float) * SR * 10);
        pad_render(&p, L, R, SR * 10);
        printf("  pad, four notes: %.1f ns a frame here\n", (double)(clock() - c0) / CLOCKS_PER_SEC * 1e9 / (SR * 10));
    }

    /* the renders */
    if (argc > 1) {
        static sq_set_t S;
        static sq_t Q;
        double bpm = 124.0, ft = 60.0 / bpm / SQ_PPQN * SR, accf = 0;
        int frames = (int)(60.0 / bpm * 4 * 8 * SR), f = 0;     /* eight bars */
        float mono[2048];

        sq_set_default(&S);
        for (int b = 0; b < 2; b++) {
            sq_roll(&S.bank[SQ_BASS][b], SQ_BASS, 9, SC_MINOR, 200 + (uint32_t)b);
            sq_roll(&S.bank[SQ_LEAD][b], SQ_LEAD, 9, SC_MINOR, 300 + (uint32_t)b);
            sq_roll(&S.bank[SQ_PAD][b], SQ_PAD, 9, SC_MINOR, 400 + (uint32_t)b);
        }
        for (int vv = 0; vv < 3; vv++) {
            S.chain[vv].count = 2;
            S.chain[vv].bank[0] = 0;
            S.chain[vv].reps[0] = 2;
            S.chain[vv].bank[1] = 1;
            S.chain[vv].reps[1] = 2;
        }
        S.swing = 20;
        sq_init(&Q, &S, out, NULL);
        for (int vv = 0; vv < 3; vv++)
            sq_chain(&Q, vv, 1);
        acid_init(&A, SR);
        A.reso = 0.8f; A.envmod = 0.6f; A.cutoff = 0.3f; A.decay = 0.3f; A.level = 0.65f;
        lead_init(&Ld, SR);
        Ld.level = 0.45f; Ld.glide = 0.25f; Ld.detune = 0.2f;
        pad_init(&P, SR);
        P.level = 0.55f;
        sq_start(&Q);

        /* the lead and the pad alone first */
        memset(L, 0, sizeof(float) * frames);
        memset(R, 0, sizeof(float) * frames);
        sq_mute(&Q, SQ_BASS, 1);
        sq_mute(&Q, SQ_PAD, 1);
        while (f < frames) {
            int m;
            sq_tick(&Q);
            accf += ft;
            m = (int)accf;
            accf -= m;
            if (f + m > frames)
                m = frames - f;
            lead_render(&Ld, L + f, m);
            f += m;
        }
        write_wav(argv[1], "lead_rolled.wav", L, NULL, frames);

        sq_init(&Q, &S, out, NULL);
        for (int vv = 0; vv < 3; vv++)
            sq_chain(&Q, vv, 1);
        sq_mute(&Q, SQ_BASS, 1);
        sq_mute(&Q, SQ_LEAD, 1);
        lead_kill(&Ld);
        sq_start(&Q);
        memset(L, 0, sizeof(float) * frames);
        f = 0;
        accf = 0;
        while (f < frames) {
            int m;
            sq_tick(&Q);
            accf += ft;
            m = (int)accf;
            accf -= m;
            if (f + m > frames)
                m = frames - f;
            pad_render(&P, L + f, R + f, m);
            f += m;
        }
        write_wav(argv[1], "pad_rolled.wav", L, R, frames);

        /* the three together */
        sq_init(&Q, &S, out, NULL);
        for (int vv = 0; vv < 3; vv++)
            sq_chain(&Q, vv, 1);
        pad_kill(&P);
        pad_nheld = 0;
        sq_start(&Q);
        memset(L, 0, sizeof(float) * frames);
        memset(R, 0, sizeof(float) * frames);
        f = 0;
        accf = 0;
        while (f < frames) {
            int m;
            sq_tick(&Q);
            accf += ft;
            m = (int)accf;
            accf -= m;
            if (f + m > frames)
                m = frames - f;
            memset(mono, 0, sizeof(float) * (size_t)m);
            acid_render(&A, mono, m);
            lead_render(&Ld, mono, m);
            for (int i = 0; i < m; i++) {
                L[f + i] += mono[i];
                R[f + i] += mono[i];
            }
            pad_render(&P, L + f, R + f, m);
            f += m;
        }
        write_wav(argv[1], "acd_trio.wav", L, R, frames);
    }

    if (fails)
        printf("%d failed\n", fails);
    else
        printf("synth: all passed\n");
    return fails ? 1 : 0;
}
