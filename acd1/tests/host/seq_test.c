/* SPDX-License-Identifier: GPL-3.0-only */
/* ACD-1's sequencer (firmware/src/dsp/acdseq.c): timing, gates, slides, banks, picks, chains, links, the live
 * controls and Roll. With a render dir, also plays a rolled bass through the acid voice (build/acid/).
 *   cc -O2 -std=c99 -Ifirmware/src/dsp -o build/host/seq_test tests/host/seq_test.c firmware/src/dsp/acdseq.c \
 *      firmware/src/dsp/acid.c -lm && build/host/seq_test build/acid */
#include "acdseq.h"
#include "acid.h"
#include <stdio.h>
#include <string.h>

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

typedef struct {
    uint32_t tick;
    int v, type, note, acc, slide, chord;
} ev_t;
static ev_t ev[8192];
static int nev;
static sq_t Q;

static void out(void *ctx, int v, int type, int note, int acc, int slide, int chord)
{
    (void)ctx;
    if (nev < 8192) {
        ev_t e = { Q.ticks, v, type, note, acc, slide, chord };
        ev[nev++] = e;
    }
}

static void run(int ticks)
{
    for (int i = 0; i < ticks; i++)
        sq_tick(&Q);
}

/* the note-ons of voice v, in order, from event `from` */
static int ons(int v, int from, int *notes, uint32_t *ticks, int max)
{
    int n = 0;
    for (int i = from; i < nev && n < max; i++)
        if (ev[i].v == v && ev[i].type == SQ_ON) {
            if (notes)
                notes[n] = ev[i].note;
            if (ticks)
                ticks[n] = ev[i].tick;
            n++;
        }
    return n;
}

static void put(sq_set_t *s, int v, int b, int i, int note, int gate, int flags)
{
    sq_step_t *st = &s->bank[v][b].step[i];
    st->note = (uint8_t)note;
    st->gate = (uint8_t)gate;
    st->flags = (uint8_t)flags;
}

/* a bank whose every step is a note `base + bank` (so the note says which bank played) */
static void fill(sq_set_t *s, int v, int b, int len)
{
    s->bank[v][b].len = (uint8_t)len;
    for (int i = 0; i < SQ_NSTEP; i++)
        put(s, v, b, i, 40 + b, GT_NOTE, 0);
}

static sq_set_t S;

static void fresh(void)
{
    sq_set_default(&S);
    nev = 0;
    sq_init(&Q, &S, out, NULL);
}

#define ST 24                          /* a 1/16 */

int main(int argc, char **argv)
{
    int notes[256];
    uint32_t ticks[256];

    /* 1. timing and gates: notes on their steps, let go half way; a rest is quiet; a tie holds; a slide glides */
    fresh();
    put(&S, 0, 0, 0, 36, GT_NOTE, SF_ACC);
    put(&S, 0, 0, 1, 38, GT_NOTE, SF_SLIDE);
    put(&S, 0, 0, 2, 43, GT_NOTE, 0);                 /* slid into */
    put(&S, 0, 0, 3, 0, GT_REST, 0);
    put(&S, 0, 0, 4, 45, GT_NOTE, 0);
    put(&S, 0, 0, 5, 0, GT_TIE, 0);                   /* step 4 held through 5 */
    S.bank[0][0].len = 6;
    sq_start(&Q);
    run(6 * ST);
    {
        /* expect: on36@0 acc, off@12, on38@24, on43@48 slide, off@60, on45@96, off@132 */
        static const struct { uint32_t t; int type, note, acc, slide; } want[] = {
            { 0, SQ_ON, 36, 1, 0 }, { 12, SQ_OFF, 36, 0, 0 }, { 24, SQ_ON, 38, 0, 0 },
            { 48, SQ_ON, 43, 0, 1 }, { 60, SQ_OFF, 43, 0, 0 }, { 96, SQ_ON, 45, 0, 0 }, { 132, SQ_OFF, 45, 0, 0 },
        };
        int k = 0;
        for (int i = 0; i < nev; i++) {
            if (ev[i].v != 0)
                continue;
            if (k < 7) {
                CHECK(ev[i].tick == want[k].t && ev[i].type == want[k].type && ev[i].note == want[k].note &&
                      ev[i].acc == want[k].acc && ev[i].slide == want[k].slide,
                      "event %d: tick %u type %d note %d acc %d slide %d", k, ev[i].tick, ev[i].type, ev[i].note,
                      ev[i].acc, ev[i].slide);
            }
            k++;
        }
        CHECK(k == 7, "%d bass events, want 7", k);
    }

    /* 2. a length of 7 comes round every 7 steps; the others keep 16 */
    fresh();
    fill(&S, 0, 0, 7);
    fill(&S, 1, 0, 16);
    sq_start(&Q);
    run(16 * ST);
    CHECK(ons(0, 0, NULL, ticks, 256) == 16, "a 7-step bank: %d notes in 16 steps", ons(0, 0, NULL, NULL, 256));
    CHECK(Q.v[0].step == 1, "the 7-step bank at step %d after 16 (want 1)", Q.v[0].step);
    CHECK(Q.v[1].step == 15, "the 16-step bank at step %d", Q.v[1].step);

    /* 3. a pick lands at the bank's end; "now" lands on the next step, in place */
    fresh();
    fill(&S, 0, 0, 16);
    fill(&S, 0, 3, 16);
    sq_start(&Q);
    run(5 * ST + 3);
    sq_pick(&Q, 0, 3, 0, 0);
    run(16 * ST);
    {
        int n = ons(0, 0, notes, ticks, 256);
        CHECK(n == 22 && notes[15] == 40 && notes[16] == 43 && ticks[16] == 16 * ST,
              "queued pick: %d notes, the 16th %d, the 17th %d at %u", n, notes[15], notes[16], ticks[16]);
    }
    fresh();
    fill(&S, 0, 0, 16);
    fill(&S, 0, 3, 16);
    sq_start(&Q);
    run(5 * ST + 3);
    sq_pick(&Q, 0, 3, 1, 0);
    run(ST);
    {
        int n = ons(0, 0, notes, ticks, 256);
        CHECK(n == 7 && notes[5] == 40 && notes[6] == 43 && ticks[6] == 6 * ST && Q.v[0].step == 6,
              "pick now: %d notes, the 6th %d, the 7th %d at %u, step %d", n, notes[5], notes[6], ticks[6],
              Q.v[0].step);
    }

    /* 4. a chain: bank 1 twice, bank 3 once, round again */
    fresh();
    fill(&S, 0, 1, 4);
    fill(&S, 0, 3, 4);
    S.chain[0].count = 2;
    S.chain[0].bank[0] = 1;
    S.chain[0].reps[0] = 2;
    S.chain[0].bank[1] = 3;
    S.chain[0].reps[1] = 1;
    sq_chain(&Q, 0, 1);
    sq_start(&Q);
    run(4 * 6 * ST);
    {
        static const int want[6] = { 41, 41, 43, 41, 41, 43 };
        int n = ons(0, 0, notes, NULL, 256), ok = n == 24;
        for (int i = 0; ok && i < 6; i++)
            ok = notes[i * 4] == want[i] && notes[i * 4 + 3] == want[i];
        CHECK(ok, "chain: %d notes; banks %d %d %d %d %d %d", n, notes[0], notes[4], notes[8], notes[12], notes[16],
              notes[20]);
    }
    /* picking by hand pauses it */
    sq_pick(&Q, 0, 3, 0, 0);
    CHECK(!Q.v[0].chain_on, "a pick left the chain on");

    /* 5. links: the pad to bank 3 takes the bass and lead with it (the lead's map says 7), together */
    fresh();
    for (int v = 0; v < 3; v++)
        for (int b = 0; b < SQ_NBANK; b++)
            fill(&S, v, b, v == 1 ? 5 : 16);           /* the lead's 5 steps: it must still land with the pad */
    S.link[0] = S.link[1] = S.link[2] = 1;
    S.map[1][3] = 7;
    sq_start(&Q);
    run(3 * ST);
    sq_pick(&Q, SQ_PAD, 3, 0, 0);
    nev = 0;
    run(16 * ST);
    {
        int b0 = Q.v[0].bank, b1 = Q.v[1].bank, b2 = Q.v[2].bank;
        int n0 = ons(0, 0, notes, ticks, 256);
        int first0 = -1, first1 = -1;
        for (int i = 0; i < n0; i++)
            if (notes[i] == 43) {
                first0 = (int)ticks[i];
                break;
            }
        n0 = ons(1, 0, notes, ticks, 256);
        for (int i = 0; i < n0; i++)
            if (notes[i] == 47) {
                first1 = (int)ticks[i];
                break;
            }
        CHECK(b0 == 3 && b1 == 7 && b2 == 3, "linked banks %d %d %d (want 3 7 3)", b0, b1, b2);
        CHECK(first0 == 16 * ST && first1 == 16 * ST, "they landed at %d and %d (want %d, with the pad)", first0,
              first1, 16 * ST);
    }
    /* alone: only the pad moves */
    sq_pick(&Q, SQ_PAD, 5, 1, 1);
    run(2 * ST);
    CHECK(Q.v[2].bank == 5 && Q.v[0].bank == 3 && Q.v[1].bank == 7, "alone: %d %d %d", Q.v[0].bank, Q.v[1].bank,
          Q.v[2].bank);
    /* a chain on a linked voice drives the group */
    S.chain[2].count = 2;
    S.chain[2].bank[0] = 1;
    S.chain[2].reps[0] = 1;
    S.chain[2].bank[1] = 2;
    S.chain[2].reps[1] = 1;
    sq_chain(&Q, 2, 1);
    run(16 * ST * 2 + 1);
    CHECK(Q.v[2].bank == 2 && Q.v[0].bank == 2 && Q.v[1].bank == 2, "chain-driven group: %d %d %d", Q.v[0].bank,
          Q.v[1].bank, Q.v[2].bank);

    /* 6. the octave shift lands on the next step; the transpose from a key */
    fresh();
    fill(&S, 0, 0, 16);
    sq_start(&Q);
    run(2 * ST + 5);
    sq_octave(&Q, 0, 1);
    CHECK(Q.v[0].oct == 0, "the octave landed mid-step");
    run(ST);
    sq_key(&Q, 0, 63);                                 /* E flat 4: +3 */
    run(ST);
    {
        int n = ons(0, 0, notes, NULL, 256);
        CHECK(n == 5 && notes[2] == 40 && notes[3] == 52 && notes[4] == 55, "octave and transpose: %d %d %d (n %d)",
              notes[2], notes[3], notes[4], n);
    }
    S.keymode[0] = KM_PLAY;
    CHECK(sq_key(&Q, 0, 50) == 0, "play-over mode took the key");

    /* 7. the sequence off lets go at once and stays quiet; on, it comes back at the bank's start */
    fresh();
    put(&S, 0, 0, 0, 36, GT_NOTE, SF_SLIDE);
    for (int i = 1; i < 16; i++)
        put(&S, 0, 0, i, 36, GT_TIE, 0);
    sq_start(&Q);
    run(3 * ST);
    nev = 0;
    sq_seq(&Q, 0, 0);
    CHECK(nev == 1 && ev[0].type == SQ_OFF, "seq off: %d events", nev);
    run(10 * ST);
    CHECK(ons(0, 0, NULL, NULL, 256) == 0, "notes with the sequence off");
    sq_seq(&Q, 0, 1);
    run(ST);
    CHECK(ons(0, 0, NULL, NULL, 256) == 0, "the sequence came back mid-bank");
    run(3 * ST);
    CHECK(ons(0, 0, notes, ticks, 256) == 1 && ticks[0] == 16 * ST, "the sequence back at %u", ticks[0]);

    /* 8. a mute is quiet at once, and the steps still run */
    fresh();
    fill(&S, 0, 0, 16);
    sq_start(&Q);
    run(ST + 1);
    sq_mute(&Q, 0, 1);
    run(4 * ST);
    CHECK(ons(0, 0, NULL, NULL, 256) == 2 && Q.v[0].step == 5, "mute: %d notes, step %d",
          ons(0, 0, NULL, NULL, 256), Q.v[0].step);

    /* 9. swing: the off-beats late; a triplet's steps 16 ticks */
    fresh();
    fill(&S, 0, 0, 16);
    S.swing = 100;
    S.bank[1][0].time = TM_16T;
    for (int i = 0; i < 16; i++)
        put(&S, 1, 0, i, 60, GT_NOTE, 0);
    sq_start(&Q);
    run(4 * ST);
    ons(0, 0, NULL, ticks, 256);
    CHECK(ticks[1] == ST + 12 && ticks[2] == 2 * ST, "swing: %u %u", ticks[1], ticks[2]);
    ons(1, 0, NULL, ticks, 256);
    CHECK(ticks[1] == 16 && ticks[2] == 32, "triplets: %u %u", ticks[1], ticks[2]);

    /* 10. the pad's chord comes with its note */
    fresh();
    put(&S, SQ_PAD, 0, 0, 57, GT_NOTE, 0);
    S.bank[SQ_PAD][0].step[0].chord = CH_MIN7;
    sq_start(&Q);
    run(1);
    CHECK(nev == 1 && ev[0].chord == CH_MIN7, "pad chord %d", nev ? ev[0].chord : -1);
    {
        int c[4], n = sq_chord(57, CH_MIN7, c);
        CHECK(n == 4 && c[1] == 60 && c[3] == 67, "chord notes");
    }

    /* 11. Roll: in the scale, the same from the same seed, a line not a drone */
    {
        sq_bank_t a, b;
        uint16_t pool = SQ_SCALE_POOL[SC_MINOR];
        int in_scale = 1, nn = 0, acc = 0, sl = 0, distinct = 0, seen[128] = { 0 };
        for (uint32_t seed = 1; seed <= 50; seed++) {
            sq_roll(&a, SQ_BASS, 9, SC_MINOR, seed);
            for (int i = 0; i < 16; i++)
                if (a.step[i].gate == GT_NOTE) {
                    int pc = (a.step[i].note - 9 + 120) % 12;
                    if (!(pool & (1u << pc)))
                        in_scale = 0;
                    nn++;
                    acc += (a.step[i].flags & SF_ACC) != 0;
                    sl += (a.step[i].flags & SF_SLIDE) != 0;
                    if (!seen[a.step[i].note]++)
                        distinct++;
                }
            CHECK(a.step[0].gate == GT_NOTE, "seed %u: the first step a rest", seed);
            CHECK(a.step[0].gate != GT_TIE, "a tie first");
        }
        CHECK(in_scale, "a rolled note out of the scale");
        CHECK(nn > 50 * 8 && nn < 50 * 15, "rolled notes: %d in 50 lines", nn);
        CHECK(acc > nn / 8 && sl > nn / 12, "accents %d, slides %d of %d", acc, sl, nn);
        CHECK(distinct >= 5, "only %d notes used", distinct);
        sq_roll(&a, SQ_LEAD, 2, SC_DORIAN, 7);
        sq_roll(&b, SQ_LEAD, 2, SC_DORIAN, 7);
        CHECK(!memcmp(&a, &b, sizeof a), "the same seed rolled two lines");
        sq_roll(&a, SQ_PAD, 9, SC_MINOR, 3);
        CHECK(a.step[0].gate == GT_NOTE && a.step[8].gate == GT_NOTE && a.step[1].gate == GT_TIE &&
              a.step[0].chord != CH_NONE, "pad roll");
        sq_set_default(&S);
        CHECK(sq_set_valid(&S), "the default set invalid");
        for (int v = 0; v < 3; v++)
            sq_roll(&S.bank[v][4], v, 9, SC_PHRYGIAN, 11);
        CHECK(sq_set_valid(&S), "a rolled set invalid");
        S.bank[0][0].len = 0;
        CHECK(!sq_set_valid(&S), "a bank of 0 steps passed");
    }

    /* the render: four rolled basslines, a bar each, through the acid voice (to listen to) */
    if (argc > 1) {
        static float buf[44100 * 10];
        static acid_t A;
        int frames = (int)(60.0 / 126.0 * 16 * 44100), f = 0;
        double frames_a_tick = 60.0 / 126.0 / SQ_PPQN * 44100, acc = 0;
        char path[512];
        FILE *fp;
        fresh();
        for (int b = 0; b < 4; b++)
            sq_roll(&S.bank[0][b], SQ_BASS, 9, SC_MINOR, 100 + (uint32_t)b);
        S.chain[0].count = 4;
        for (int b = 0; b < 4; b++) {
            S.chain[0].bank[b] = (uint8_t)b;
            S.chain[0].reps[b] = 1;
        }
        sq_chain(&Q, 0, 1);
        acid_init(&A, 44100.0f);
        A.reso = 0.8f;
        A.envmod = 0.6f;
        A.cutoff = 0.3f;
        sq_start(&Q);
        memset(buf, 0, sizeof buf);
        while (f < frames) {
            int e0 = nev, m;
            sq_tick(&Q);
            for (int i = e0; i < nev; i++)
                if (ev[i].v == 0) {
                    if (ev[i].type == SQ_ON)
                        acid_note(&A, ev[i].note, ev[i].acc, ev[i].slide);
                    else
                        acid_gate_off(&A);
                }
            nev = 0;
            acc += frames_a_tick;
            m = (int)acc;
            acc -= m;
            if (f + m > frames)
                m = frames - f;
            acid_render(&A, buf + f, m);
            f += m;
        }
        snprintf(path, sizeof path, "%s/acid_rolled.wav", argv[1]);
        fp = fopen(path, "wb");
        if (fp) {
            unsigned data = (unsigned)frames * 2u, riff = data + 36u;
            unsigned char h[44] = { 'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0,
                                    1, 0, 1, 0, 0x44, 0xAC, 0, 0, 0x88, 0x58, 1, 0, 2, 0, 16, 0, 'd', 'a', 't', 'a' };
            for (int i = 0; i < 4; i++) {
                h[4 + i] = (unsigned char)(riff >> (8 * i));
                h[40 + i] = (unsigned char)(data >> (8 * i));
            }
            fwrite(h, 1, 44, fp);
            for (int i = 0; i < frames; i++) {
                float x = buf[i] > 1.0f ? 1.0f : buf[i] < -1.0f ? -1.0f : buf[i];
                short s = (short)(x * 32000.0f);
                fputc(s & 255, fp);
                fputc((s >> 8) & 255, fp);
            }
            fclose(fp);
            printf("  wrote %s\n", path);
        }
    }

    if (fails)
        printf("%d failed\n", fails);
    else
        printf("seq: all passed\n");
    return fails ? 1 : 0;
}
