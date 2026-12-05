/* SPDX-License-Identifier: GPL-3.0-only */
/* ACD-1's engine (firmware/src/dsp/acd.c): the clock, MIDI out and in, the keys, the live commands, the sets,
 * the parameters and pages, the master. With a render dir, a jam on the first set (build/acid/acd_jam.wav) and
 * four bars of each factory set (acd_sets.wav).
 *   cc -O2 -ffp-contract=off -std=c99 -DEN_HOST -Ifirmware/src/dsp -o build/host/acd_test tests/host/acd_test.c \
 *      firmware/src/dsp/acd.c firmware/src/dsp/acdseq.c firmware/src/dsp/acid.c firmware/src/dsp/lead.c \
 *      firmware/src/dsp/pad.c -lm */
#include "acd.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define SR 44100
static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

/* MIDI out, as the app would send it */
static uint32_t mo[65536][3];
static int nmo;
void ac_midi_out(uint32_t st, uint32_t d1, uint32_t d2)
{
    if (nmo < 65536) {
        mo[nmo][0] = st;
        mo[nmo][1] = d1;
        mo[nmo][2] = d2;
        nmo++;
    }
}
static int count_mo(uint32_t st, uint32_t mask)
{
    int n = 0;
    for (int i = 0; i < nmo; i++)
        if ((mo[i][0] & mask) == st)
            n++;
    return n;
}

static int32_t buf[2 * SR * 64];

/* render n frames in the device's blocks (128) */
static void render(int32_t *out, int n)
{
    while (n > 0) {
        int k = n > 128 ? 128 : n;
        ac_render(out, (uint32_t)k, 2048);
        out += 2 * k;
        n -= k;
    }
}
static double rms(const int32_t *b, int n)
{
    double s = 0;
    for (int i = 0; i < 2 * n; i++)
        s += (double)b[i] * b[i];
    return sqrt(s / (2.0 * (n > 0 ? n : 1))) / 8300000.0;
}
static void settle(void) { render(buf, 256); }    /* drain the commands */

static void write_wav(const char *dir, const char *name, const int32_t *b, int n)
{
    char path[512];
    FILE *fp;
    unsigned data = (unsigned)n * 4u, riff = data + 36u;
    unsigned char h[44] = { 'R', 'I', 'F', 'F', 0, 0, 0, 0, 'W', 'A', 'V', 'E', 'f', 'm', 't', ' ', 16, 0, 0, 0,
                            1, 0, 2, 0, 0x44, 0xAC, 0, 0, 0x10, 0xB1, 2, 0, 4, 0, 16, 0, 'd', 'a', 't', 'a' };
    int32_t pk = 0;
    for (int i = 0; i < 4; i++) {
        h[4 + i] = (unsigned char)(riff >> (8 * i));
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
    for (int i = 0; i < 2 * n; i++) {
        short s = (short)(b[i] >> 8);
        if (b[i] > pk)
            pk = b[i];
        if (-b[i] > pk)
            pk = -b[i];
        fputc(s & 255, fp);
        fputc((s >> 8) & 255, fp);
    }
    fclose(fp);
    printf("  wrote %s (peak %.2f)\n", path, pk / 8388608.0);
}

int main(int argc, char **argv)
{
    char t[16];

    /* 0. the set fits a flash object, every factory set is valid, a bad value is caught */
    {
        static ac_set_t s;
        CHECK(sizeof(ac_set_t) <= 3840u, "a set is %u bytes (3840 at most)", (unsigned)sizeof(ac_set_t));
        for (int i = 0; i < AC_NSET; i++) {
            ac_set_recipe(i, &s);
            CHECK(ac_set_valid(&s), "factory set %d (%s) invalid", i, ac_set_title(i));
        }
        s.par[P_B_CUT] = 200;
        CHECK(!ac_set_valid(&s), "a cutoff of 200 passed");
        printf("  a set: %u bytes\n", (unsigned)sizeof(ac_set_t));
    }

    /* 1. every parameter has a name and a text at its ends; every set parameter is on exactly one page (the
     * device's on none) */
    {
        int seen[P_NPARAMS] = { 0 };
        for (int i = 0; i < P_NPARAMS; i++) {
            const ac_param_t *p = ac_param_info(i);
            CHECK(p->name && p->name[0] && p->lo <= p->def && p->def <= p->hi, "param %d", i);
            ac_param_text(i, p->lo, t);
            CHECK(t[0] && strlen(t) < 16, "param %d (%s) text at lo", i, p->name);
            ac_param_text(i, p->hi, t);
            CHECK(t[0] && strlen(t) < 16, "param %d (%s) text at hi", i, p->name);
        }
        for (int v = -1; v < SQ_NVOICE; v++)
            for (int pg = 0; pg < ac_pages(v); pg++) {
                CHECK(ac_page_name(v, pg)[0], "page %d of voice %d has no name", pg, v);
                for (int k = 0; k < 4; k++) {
                    int p = ac_page_param(v, pg, k);
                    if (p >= 0)
                        seen[p]++;
                }
            }
        for (int i = 0; i < P_NSET; i++)
            CHECK(seen[i] == 1, "%s (%d) is on %d pages", ac_param_info(i)->name, i, seen[i]);
        ac_param_text(P_DJ, -40, t);
        CHECK(!strcmp(t, "LP 40"), "DJ text '%s'", t);
        ac_param_text(P_V(SQ_LEAD, VK_PAN), -20, t);
        CHECK(!strcmp(t, "L20"), "pan text '%s'", t);
    }

    /* 2. quiet when stopped; the clock: ticks on time; notes from every voice; MIDI out notes and clock */
    ac_init();
    settle();
    render(buf, SR);
    CHECK(rms(buf, SR) == 0.0, "sound while stopped: %g", rms(buf, SR));
    nmo = 0;
    ac_play();
    {
        int beats = 16, n = (int)((double)beats * 60.0 / 126.0 * SR);
        uint32_t t0;
        render(buf, 1);
        t0 = ac_ticks;
        render(buf, n);
        CHECK(abs((int)(ac_ticks - t0) - beats * SQ_PPQN) <= 1, "%u ticks in 16 beats (want %d)", ac_ticks - t0,
              beats * SQ_PPQN);
        CHECK(ac_notes > 20, "only %u notes in four bars", ac_notes);
        CHECK(rms(buf, n) > 0.02, "quiet while playing: %g", rms(buf, n));
        CHECK(ac_level[0] > 0.0f || ac_level[1] > 0.0f, "no levels");
        CHECK(count_mo(0xFA, 0xFF) == 1, "MIDI START out %d", count_mo(0xFA, 0xFF));
        CHECK(abs(count_mo(0xF8, 0xFF) - beats * 24) <= 2, "MIDI clocks out %d (want %d)", count_mo(0xF8, 0xFF),
              beats * 24);
        CHECK(count_mo(0x90, 0xFF) > 5 && count_mo(0x91, 0xFF) > 0 && count_mo(0x92, 0xFF) > 0,
              "MIDI notes out: bass %d lead %d pad %d", count_mo(0x90, 0xFF), count_mo(0x91, 0xFF),
              count_mo(0x92, 0xFF));
        for (int i = 0; i < 2 * n; i++)
            if (buf[i] > 8400000 || buf[i] < -8400000) {
                CHECK(0, "sample %d out of range: %d", i, buf[i]);
                break;
            }
    }

    /* 3. a linked pick: the pad to bank 3 takes the others (and stops the bass's chain driving them) */
    ac_pick(SQ_PAD, 3, 0, 0);
    render(buf, (int)(4 * 60.0 / 126.0 * SR) + 512);
    CHECK(ac_sq.v[0].bank == 3 && ac_sq.v[1].bank == 3 && ac_sq.v[2].bank == 3, "linked pick: %d %d %d",
          ac_sq.v[0].bank, ac_sq.v[1].bank, ac_sq.v[2].bank);
    render(buf, (int)(8 * 60.0 / 126.0 * SR));
    CHECK(ac_sq.v[0].bank == 3, "the bass's chain moved the group on after a pick (bank %d)", ac_sq.v[0].bank);
    /* the octave shift */
    ac_octave(SQ_BASS, 1);
    render(buf, 6000);                                 /* past the next step */
    CHECK(ac_sq.v[0].oct == 1, "octave %d", ac_sq.v[0].oct);
    /* transpose by key (the bass's keys transpose) */
    ac_key(SQ_BASS, 63, 1);
    render(buf, 256);
    CHECK(ac_sq.v[0].transpose == 3, "transpose %d", ac_sq.v[0].transpose);
    ac_key(SQ_BASS, 63, 0);

    /* 4. stopped: the lead from the keys, and let go */
    ac_stop();
    render(buf, SR * 3);
    nmo = 0;
    ac_key(SQ_LEAD, 60, 1);
    render(buf, SR / 2);
    CHECK(rms(buf + SR / 2, SR / 4) > 0.01, "the lead's key is quiet: %g", rms(buf + SR / 2, SR / 4));
    CHECK(count_mo(0x91, 0xFF) == 1, "the key's note out: %d", count_mo(0x91, 0xFF));
    ac_key(SQ_LEAD, 60, 0);
    render(buf, SR * 6);
    CHECK(rms(buf + SR * 5 * 2, SR / 2) < 1e-4, "the lead still sounds after its key: %g",
          rms(buf + SR * 5 * 2, SR / 2));
    /* the pad's Chord: one key, three notes */
    ac_set_param(P_P_CHORD, CH_MIN);
    nmo = 0;
    ac_key(SQ_PAD, 57, 1);
    render(buf, 4096);
    CHECK(count_mo(0x92, 0xFF) == 1, "pad key: %d notes out", count_mo(0x92, 0xFF));
    ac_key(SQ_PAD, 57, 0);
    ac_set_param(P_P_CHORD, 0);
    render(buf, SR * 8);
    /* MIDI in on the bass's channel plays the bass (stopped: no transpose) */
    ac_midi_in(0x90, 45, 100);
    render(buf, SR / 4);
    CHECK(rms(buf + SR / 8 * 2, SR / 16) > 0.01, "a note in on channel 1 is quiet");
    ac_midi_in(0x80, 45, 0);
    render(buf, SR);

    /* 5. MIDI clock in: START, then 24 a beat at 120 BPM: the sequencer follows, four ticks a clock */
    {
        double gap = SR * 60.0 / (120.0 * 24.0), at = 0;
        int done = 0;
        uint32_t t0;
        ac_midi_in(0xFA, 0, 0);
        settle();
        t0 = ac_ticks;
        for (int c = 0; c < 24 * 8; c++) {
            int n;
            ac_midi_in(0xF8, 0, 0);
            at += gap;
            n = (int)at - done;
            render(buf, n);
            done += n;
        }
        CHECK(ac_ext, "not following the clock");
        CHECK(fabsf(ac_bpm - 120.0f) < 1.0f, "the clock's tempo %.1f", (double)ac_bpm);
        CHECK(abs((int)(ac_ticks - t0) - 8 * SQ_PPQN) <= 4, "%u ticks for 8 beats of clock (want %d)",
              ac_ticks - t0, 8 * SQ_PPQN);
        ac_midi_in(0xFC, 0, 0);
        render(buf, SR);
        CHECK(!ac_playing, "still playing after STOP");
        render(buf, SR);
        CHECK(!ac_ext, "still on the clock a second after it stopped");
    }

    /* 6. the DJ filter darkens, the remote silences */
    {
        double open, closed;
        ac_set_param(P_DJ, 0);
        ac_play();
        render(buf, SR * 2);
        open = 0;
        for (int i = 2; i < 2 * SR * 2; i += 2)
            open += fabs((double)buf[i] - buf[i - 2]);
        ac_set_param(P_DJ, -90);
        render(buf, SR / 2);
        render(buf, SR * 2);
        closed = 0;
        for (int i = 2; i < 2 * SR * 2; i += 2)
            closed += fabs((double)buf[i] - buf[i - 2]);
        CHECK(closed < open * 0.5, "DJ low-pass: %g vs %g", closed, open);
        ac_set_param(P_DJ, 0);
        ac_remote(1);
        render(buf, SR);
        CHECK(rms(buf + SR, SR / 4) < 1e-4, "remote not silent");
        ac_remote(0);
        settle();
    }

    /* 7. how fast: the whole engine, playing (information) */
    {
        clock_t c0;
        ac_init();
        ac_play();
        c0 = clock();
        render(buf, SR * 10);
        printf("  engine: %.1f ns a frame here\n", (double)(clock() - c0) / CLOCKS_PER_SEC * 1e9 / (SR * 10));
    }

    /* the renders */
    if (argc > 1) {
        int bar = (int)(4 * 60.0 / 126.0 * SR), f = 0;
        ac_init();
        ac_play();
        /* sixteen bars of the first set, played: the cutoff opened, the bass up an octave, the DJ filter swept
         * down and back, the lead's sequence off and a held key over it */
        for (int b = 0; b < 16; b++) {
            for (int s = 0; s < 16; s++) {
                int k = bar / 16;
                if (b >= 2 && b < 6)
                    ac_set_param(P_B_CUT, 30 + ((b - 2) * 16 + s) * 40 / 64);
                if (b >= 10 && b < 12)
                    ac_set_param(P_DJ, -((b - 10) * 16 + s) * 80 / 32);
                if (b == 12 && s == 0)
                    ac_set_param(P_DJ, 0);
                render(buf + 2 * f, k);
                f += k;
            }
            if (b == 5)
                ac_octave(SQ_BASS, 1);
            if (b == 7)
                ac_octave(SQ_BASS, 0);
            if (b == 7)
                ac_seq(SQ_LEAD, 0);
            if (b == 8)
                ac_key(SQ_LEAD, 69, 1);
            if (b == 9)
                ac_key(SQ_LEAD, 69, 0);
            if (b == 13)
                ac_seq(SQ_LEAD, 1);
        }
        write_wav(argv[1], "acd_jam.wav", buf, f);

        f = 0;
        for (int i = 0; i < AC_NSET; i++) {
            int n;
            ac_stop();
            settle();
            ac_set_recipe(i, &ac_set);
            ac_reload();
            ac_play();
            settle();
            n = (int)(4 * 4 * 60.0 / ac_set.par[P_TEMPO] * SR);
            render(buf + 2 * f, n);
            f += n;
        }
        write_wav(argv[1], "acd_sets.wav", buf, f);
    }

    if (fails)
        printf("%d failed\n", fails);
    else
        printf("acd: all passed\n");
    return fails ? 1 : 0;
}
