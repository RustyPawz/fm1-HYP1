/* SPDX-License-Identifier: GPL-3.0-only */
/* RTM-8's sequencer and engine: steps, sub-steps, probability, accents, the bass's gates and slides, picks on
 * the bar, the chain, mutes, the fill, the step loop, shuffle, MIDI clock in and out, and every factory set
 * played through the whole engine (8 bars each, as WAVs in the folder given). */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "acd.h"
#include "rtseq.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

/* ---------------------------------------------------------- the sequencer alone --- */
static int hits[RS_NDRUM], hit_vel[RS_NDRUM], ons, offs, slides, last_note;
static uint32_t hit_tick[RS_NDRUM][64];
static rs_t *cur;
static void out(void *ctx, int type, int t, int note, int vel, int slide)
{
    (void)ctx;
    if (type == RS_HIT) {
        if (hits[t] < 64)
            hit_tick[t][hits[t]] = cur->ticks;
        hits[t]++;
        hit_vel[t] = vel;
    } else if (type == RS_ON) {
        ons++;
        slides += slide;
        last_note = note;
    } else
        offs++;
}
static void reset(void) { memset(hits, 0, sizeof hits); ons = offs = slides = 0; }
static void run(rs_t *q, int ticks) { while (ticks--) rs_tick(q); }

static void seq_tests(void)
{
    static rs_set_t s;
    rs_t q;
    rs_pat_t *p = &s.pat[0];
    int i;
    rs_set_default(&s);
    CHECK(rs_set_valid(&s), "default set invalid");
    p->on[0] = 0x1111u;                /* kick on 1, 5, 9, 13 */
    p->on[1] = 1u << 4;
    rs_set_sub(p, 1, 4, 3);            /* the snare: three sub-steps */
    p->acc = 1u;
    p->on[2] = 0xFFFFu;
    for (i = 0; i < 16; i++)
        rs_set_prob(p, 2, i, 2);       /* hats half the time */
    p->bflag[0] = GT_NOTE | BF_SLIDE;
    p->note[0] = 40;
    p->bflag[1] = GT_NOTE;
    p->note[1] = 43;
    p->bflag[2] = GT_TIE;
    p->bflag[3] = GT_REST;
    rs_init(&q, &s, out, 0);
    cur = &q;
    reset();
    rs_start(&q);
    run(&q, 24 * 16);
    CHECK(hits[0] == 4, "kick hits %d", hits[0]);
    CHECK(hits[1] == 3, "snare (three sub-steps) %d", hits[1]);
    CHECK(hits[1] == 3 && hit_tick[1][1] - hit_tick[1][0] == 8, "sub-step gap %u", hit_tick[1][1] - hit_tick[1][0]);
    CHECK(hits[2] > 2 && hits[2] < 14, "hats at 50%%: %d of 16", hits[2]);
    CHECK(ons == 2 && slides == 1, "bass: %d notes, %d slides", ons, slides);
    CHECK(offs == 1, "bass offs %d (the tie holds, the rest lets go)", offs);
    /* an accent: the first kick at 127 */
    reset();
    rs_stop(&q);
    rs_start(&q);
    run(&q, 1);
    CHECK(hit_vel[0] == 127, "accented kick vel %d", hit_vel[0]);
    run(&q, 24 * 4);
    CHECK(hit_vel[0] == 92, "plain kick vel %d", hit_vel[0]);
    /* a pick waits for the bar */
    s.pat[3].on[4] = 1u;
    rs_pick(&q, 3, 0);
    CHECK(q.pat == 0, "picked at once");
    run(&q, 24 * 12 - 1);
    CHECK(q.pat == 0, "pattern changed before the bar's end");
    run(&q, 2);
    CHECK(q.pat == 3, "pattern %d after the bar", q.pat);
    /* now: on the next step */
    rs_pick(&q, 0, 1);
    run(&q, 24);
    CHECK(q.pat == 0, "a pick now didn't land on the next step");
    /* mutes */
    reset();
    rs_mute(&q, 0, 1);
    run(&q, 24 * 16);
    CHECK(hits[0] == 0, "muted kick played %d", hits[0]);
    rs_mute(&q, 0, 0);
    /* the step loop: steps 4..5 */
    rs_loop(&q, 4, 2);
    reset();
    run(&q, 24 * 8);
    CHECK(hits[1] == 4 * 3 && hits[0] == 4, "loop 5-6: snare %d, kick %d", hits[1], hits[0]);
    rs_loop(&q, 0, 0);
    run(&q, 48);
    CHECK(!q.loop_on, "the loop didn't let go");
    /* the fill: the snare rolls */
    rs_stop(&q);
    rs_start(&q);
    rs_fill(&q, 1);
    reset();
    run(&q, 24 * 16);
    CHECK(hits[1] > 10, "fill snare %d", hits[1]);
    rs_fill(&q, 0);
    /* the chain */
    s.chain[0] = 1, s.chain[1] = 2, s.chain_n = 2;
    rs_stop(&q);
    rs_chain(&q, 1);
    rs_start(&q);
    CHECK(q.pat == 1, "chain starts at %d", q.pat);
    run(&q, 24 * 16 + 1);
    CHECK(q.pat == 2, "chain second %d", q.pat);
    run(&q, 24 * 16);
    CHECK(q.pat == 1, "chain wraps %d", q.pat);
    rs_pick(&q, 0, 0);
    CHECK(!q.chain_on, "a pick leaves the chain on");
    /* shift and clear */
    rs_shift(p, 0, 1);
    CHECK(p->on[0] == 0x2222u, "shift kick %x", p->on[0]);
    rs_shift(p, 0, -1);
    rs_shift(p, RS_BASS, 1);
    CHECK(p->note[1] == 40 && p->note[2] == 43, "shift bass");
    rs_clear(p, RS_ACC);
    CHECK(p->acc == 0, "clear accent");
    /* shuffle: the even steps late */
    p->shuffle = 100;
    p->on[3] = 0x3u;
    rs_stop(&q);
    rs_pick(&q, 0, 0);
    rs_start(&q);
    reset();
    run(&q, 60);
    CHECK(hits[3] == 2 && hit_tick[3][1] == 36, "shuffle: second step at %u", hit_tick[3][1]);
    /* roll */
    rs_roll_bass(&s.pat[5], 9, 7);
    CHECK(rs_set_valid(&s), "rolled set invalid");
    {
        int n = 0;
        for (i = 0; i < 16; i++)
            n += (s.pat[5].bflag[i] & BF_GATE) == GT_NOTE;
        CHECK(n >= 6, "roll notes %d", n);
    }
}

/* ---------------------------------------------------------- the engine --- */
static int midi_clocks, midi_notes;
void ac_midi_out(uint32_t st, uint32_t d1, uint32_t d2)
{
    (void)d1, (void)d2;
    if (st == 0xF8u)
        midi_clocks++;
    else if ((st & 0xF0u) == 0x90u)
        midi_notes++;
}

static void wav(const char *path, const int32_t *x, int frames)
{
    FILE *f = fopen(path, "wb");
    unsigned v;
    int i;
    if (!f)
        return;
    fwrite("RIFF", 1, 4, f); v = 36 + frames * 4; fwrite(&v, 4, 1, f);
    fwrite("WAVEfmt ", 1, 8, f); v = 16; fwrite(&v, 4, 1, f); v = 1 | 2 << 16; fwrite(&v, 4, 1, f);
    v = 44100; fwrite(&v, 4, 1, f); v = 44100 * 4; fwrite(&v, 4, 1, f); v = 4 | 16 << 16; fwrite(&v, 4, 1, f);
    fwrite("data", 1, 4, f); v = frames * 4; fwrite(&v, 4, 1, f);
    for (i = 0; i < 2 * frames; i++) {
        short s = (short)(x[i] >> 8);
        fwrite(&s, 2, 1, f);
    }
    fclose(f);
}

static void engine_tests(const char *dir)
{
    static int32_t buf[44100 * 2 * 20];
    int s;
    ac_init();
    CHECK(ac_set_valid(&ac_set), "set 1 invalid");
    for (s = 0; s < AC_NSET; s++) {
        int frames, i, bars = 8;
        double sum = 0;
        float peak = 0;
        uint32_t notes0;
        ac_set_recipe(s, &ac_set);
        CHECK(ac_set_valid(&ac_set), "set %d invalid", s + 1);
        ac_reload();
        ac_chain(1);
        ac_play();
        notes0 = ac_notes;
        frames = (int)(44100.0 * 60.0 / ac_set.par[P_TEMPO] * 4 * bars);
        if (frames > 44100 * 20)
            frames = 44100 * 20;
        for (i = 0; i < frames; i += 256)
            ac_render(buf + 2 * i, frames - i < 256 ? (uint32_t)(frames - i) : 256u, 4096u / 2u);
        for (i = 0; i < 2 * frames; i++) {
            float v = fabsf((float)buf[i] / 8388608.0f);
            CHECK(v == v, "NaN");
            sum += (double)v * v;
            if (v > peak)
                peak = v;
        }
        printf("  set %d %-11s %u hits and notes, peak %.2f, rms %.3f, chain at pattern %d\n", s + 1, ac_set_title(s),
               (unsigned)(ac_notes - notes0), (double)peak, sqrt(sum / (2.0 * frames)), ac_rs.pat + 1);
        CHECK(ac_notes - notes0 > 100u, "set %d: few notes", s + 1);
        CHECK(peak > 0.2f && peak < 0.999f, "set %d: peak %.2f", s + 1, (double)peak);
        if (dir) {
            char p[256];
            snprintf(p, sizeof p, "%s/rtm-set%d.wav", dir, s + 1);
            wav(p, buf, frames);
        }
        ac_stop();
        ac_render(buf, 64, 2048u);
    }
    /* MIDI clock out while playing: 24 a beat */
    midi_clocks = 0;
    ac_set_param(P_TEMPO, 120);
    ac_play();
    {
        int i;
        for (i = 0; i < 44100; i += 256)
            ac_render(buf, 256, 2048u);
    }
    CHECK(midi_clocks >= 46 && midi_clocks <= 50, "MIDI clocks a second at 120: %d", midi_clocks);
    CHECK(midi_notes > 0, "no MIDI notes out");
    /* MIDI clock in: follows 140 */
    {
        int i, k;
        ac_midi_in(0xFAu, 0, 0);
        for (k = 0; k < 24 * 4; k++) {
            ac_midi_in(0xF8u, 0, 0);
            for (i = 0; i < 788; i += 197)
                ac_render(buf, 197, 2048u);
        }
        CHECK(ac_ext && fabsf(ac_bpm - 140.0f) < 3.0f, "clock in: ext %d, bpm %.1f", ac_ext, (double)ac_bpm);
        ac_midi_in(0xFCu, 0, 0);
        ac_render(buf, 64, 2048u);
        CHECK(!ac_playing, "clock stop");
    }
    /* a drum from MIDI in, and a pad hit */
    {
        uint32_t n0 = ac_notes;
        ac_midi_in(0x99u, 36u, 100u);
        ac_hit(4, 127);
        ac_render(buf, 64, 2048u);
        CHECK(ac_notes == n0 + 2, "MIDI in / hit: %u", (unsigned)(ac_notes - n0));
    }
    /* every parameter's text, in range */
    {
        int p;
        char t[16];
        for (p = 0; p < P_NPARAMS; p++) {
            const ac_param_t *pi = ac_param_info(p);
            ac_param_text(p, pi->def, t);
            CHECK(t[0] != 0, "param %d (%s) has no text", p, pi->name);
            CHECK(pi->def >= pi->lo && pi->def <= pi->hi, "param %s default out of range", pi->name);
        }
        for (p = 0; p < RS_NTRACK; p++) {
            int b, k;
            for (b = 0; b < ac_banks(p); b++)
                for (k = 0; k < 4; k++)
                    CHECK(ac_bank_param(p, b, k) < P_NSET, "track %d bank %d knob %d", p, b, k);
        }
    }
    printf("  a set is %u bytes\n", (unsigned)sizeof(ac_set_t));
    CHECK(sizeof(ac_set_t) <= 3840u, "a set is %u bytes", (unsigned)sizeof(ac_set_t));
}

int main(int argc, char **argv)
{
    seq_tests();
    engine_tests(argc > 1 ? argv[1] : NULL);
    printf(fails ? "rtm: %d failed\n" : "rtm: all ok\n", fails);
    return fails != 0;
}
