/* SPDX-License-Identifier: GPL-3.0-only */
/* RTM-8's sequencer: sixteen patterns, each six drum tracks, an accent track and a bass line, up to 32 steps.
 *
 *   DRUM STEP   on or off; sub-steps (1..4 hits inside the step, a ratchet); a probability (100, 75, 50, 25 %).
 *   ACCENT      a track of its own: an accented step plays every drum on it (and the bass) louder.
 *   BASS STEP   a note, a gate (rest, note, tie), accent, slide. A note is held half a step; slid, it is held
 *               into the next note, which glides; a tie holds the note before it.
 *   PATTERN     a length (1..32 steps), a time (1/16, 1/16 triplet, 1/8, 1/32) and a shuffle; picked while it
 *               plays, the next waits for the end of the pattern playing (or lands on the next step).
 *   CHAIN       up to 16 patterns played in turn, on or off.
 *   LIVE        mutes (each track), a fill (while held: the snare and hats roll, building to the bar's end), a
 *               step loop (a few steps repeated while held), all landing on the next step.
 *
 * Time is in ticks, RS_PPQN a beat: the engine calls rs_tick() as its clock (or MIDI clock) runs. Events come out
 * through the callback, in order, during rs_tick() and the calls that change things. No floats. */
#pragma once
#include <stdint.h>

#define RS_NDRUM 6
#define RS_NTRACK 8                    /* the drums, then the bass and the accent */
#define RS_BASS 6
#define RS_ACC 7
#define RS_NPAT 16
#define RS_NSTEP 32
#define RS_NCHAIN 16
#define RS_PPQN 96

enum { GT_REST, GT_NOTE, GT_TIE };
#define BF_GATE 3u                     /* a bass step's flags: the gate (GT_*), accent, slide */
#define BF_ACC 4u
#define BF_SLIDE 8u
enum { TM_16, TM_16T, TM_8, TM_32, RS_NTIME };
extern const char *const RS_TIME_NAME[RS_NTIME];
extern const char *const RS_PROB_NAME[4];   /* "100%", "75%", "50%", "25%" */

typedef struct {
    uint32_t on[RS_NDRUM];             /* bit s: step s plays */
    uint32_t sub[2][RS_NDRUM];         /* sub-steps - 1, two bits a step (the low bit in [0], the high in [1]) */
    uint32_t prob[2][RS_NDRUM];        /* probability 100 / 75 / 50 / 25 %, likewise */
    uint32_t acc;                      /* the accent track */
    uint8_t note[RS_NSTEP];            /* the bass's notes (MIDI) */
    uint8_t bflag[RS_NSTEP];           /* BF_* */
    uint8_t len, time, shuffle, rsv;   /* 1..32; TM_*; 0..100 (50% to 75%) */
} rs_pat_t;

typedef struct {
    rs_pat_t pat[RS_NPAT];
    uint8_t chain[RS_NCHAIN];          /* 0..15 */
    uint8_t chain_n, first, rsv[2];    /* entries in use; the pattern a set starts on */
} rs_set_t;

/* what comes out: a drum hit (track 0..5, velocity 0..127), or a bass note on (note, accent, slide) / off */
enum { RS_HIT, RS_ON, RS_OFF };
typedef void (*rs_out_fn)(void *ctx, int type, int track, int note, int vel, int slide);

typedef struct {
    rs_set_t *set;
    rs_out_fn out;
    void *ctx;
    int playing;
    uint32_t ticks;                    /* since start */
    uint32_t next_at;                  /* the tick the next step starts on */
    int pat, queued, qnow;             /* the pattern playing; one picked (-1 none); to land on the next step */
    int chain_on, chain_pos;
    int step;                          /* the step playing (-1 before the first) */
    uint8_t mute[RS_NTRACK];
    int fill;                          /* held */
    int loop_on, loop_from, loop_len;  /* the step loop */
    int loop_to;                       /* a step loop asked for: lands on the next step (-1 off, else from) */
    int loop_to_len;
    /* ratchets under way: the next hit's tick, hits left, the gap, the velocity */
    uint32_t r_at[RS_NDRUM];
    int r_left[RS_NDRUM], r_gap[RS_NDRUM], r_vel[RS_NDRUM];
    int held, hold, bass_note;         /* the bass: a note sounding; held into the next step; the note */
    uint32_t off_at;                   /* when its gate lets go (0: not this step) */
    uint32_t rng;
} rs_t;

void rs_set_default(rs_set_t *s);      /* empty patterns of 16 steps */
int rs_set_valid(const rs_set_t *s);
void rs_init(rs_t *q, rs_set_t *set, rs_out_fn out, void *ctx);
void rs_start(rs_t *q);                /* from the first step of the pattern it's on */
void rs_stop(rs_t *q);                 /* the bass's note off */
void rs_tick(rs_t *q);
int rs_step_ticks(int time);

void rs_pick(rs_t *q, int pat, int now);
void rs_chain(rs_t *q, int on);        /* from its first entry */
void rs_mute(rs_t *q, int track, int on);
void rs_fill(rs_t *q, int on);
void rs_loop(rs_t *q, int from, int len);   /* len 0: off */

/* a drum step's sub-steps (1..4) and probability (0..3: 100 .. 25 %) */
int rs_sub(const rs_pat_t *p, int d, int s);
void rs_set_sub(rs_pat_t *p, int d, int s, int n);
int rs_prob(const rs_pat_t *p, int d, int s);
void rs_set_prob(rs_pat_t *p, int d, int s, int v);
/* a pattern's steps moved by n (+: later), around its length: one track (0..7) */
void rs_shift(rs_pat_t *p, int track, int n);
void rs_clear(rs_pat_t *p, int track);   /* -1: every track */
/* ROLL: a new bass line in a key (root 0..11), minor, from a seed; same seed, same line */
void rs_roll_bass(rs_pat_t *p, int root, uint32_t seed);
